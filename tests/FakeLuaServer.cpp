// A stand-in for lua-language-server in the widget tests: it speaks just enough of the Language
// Server Protocol over stdin and stdout. Every opened or changed document gets one warning on
// its first line; a hover answers "fake hover" in a code fence; a definition is line 3 of the
// workspace file FAKE_DEFINITION names (relative to the root), or of the document asked about.

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {

std::string field(const std::string& body, const std::string& key)
{
    const std::string quoted = "\"" + key + "\":";
    const std::size_t at = body.find(quoted);
    if (at == std::string::npos) {
        return {};
    }
    std::size_t start = at + quoted.size();
    if (body[start] == '"') {
        const std::size_t end = body.find('"', start + 1);
        return body.substr(start + 1, end - start - 1);
    }
    std::size_t end = start;
    while (end < body.size() && body[end] != ',' && body[end] != '}') {
        ++end;
    }
    return body.substr(start, end - start);
}

void send(const std::string& body)
{
    std::cout << "Content-Length: " << body.size() << "\r\n\r\n" << body << std::flush;
}

void reply(const std::string& id, const std::string& result)
{
    send("{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":" + result + "}");
}

} // namespace

int main()
{
#ifdef _WIN32
    // The protocol counts bytes: no \r added to every \n, as text mode would.
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    std::string root;
    for (;;) {
        std::string line;
        std::size_t length = 0;
        while (std::getline(std::cin, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (line.empty()) {
                break;
            }
            if (line.rfind("Content-Length:", 0) == 0) {
                length = static_cast<std::size_t>(std::stoul(line.substr(15)));
            }
        }
        if (!std::cin || length == 0) {
            return 0;
        }
        std::string body(length, '\0');
        std::cin.read(body.data(), static_cast<std::streamsize>(length));
        const std::string method = field(body, "method");
        const std::string id = field(body, "id");
        if (method == "initialize") {
            root = field(body, "rootUri");
            reply(id, "{\"capabilities\":{\"hoverProvider\":true,\"definitionProvider\":true}}");
        } else if (method == "textDocument/didOpen" || method == "textDocument/didChange") {
            const std::string uri = field(body, "uri");
            send("{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/publishDiagnostics\",\"params\":"
                 "{\"uri\":\"" + uri + "\",\"diagnostics\":[{\"range\":{\"start\":{\"line\":0,"
                 "\"character\":0},\"end\":{\"line\":0,\"character\":4}},\"severity\":2,"
                 "\"message\":\"fake warning\"},{\"range\":{\"start\":{\"line\":0,\"character\":"
                 "0},\"end\":{\"line\":0,\"character\":1}},\"severity\":4,\"message\":\"a hint\"}]}}");
        } else if (method == "textDocument/hover") {
            reply(id, "{\"contents\":{\"kind\":\"markdown\",\"value\":\"```lua\\nfunction foo()\\n```"
                      "\\nfake hover\"}}");
        } else if (method == "textDocument/definition") {
            const char* target = std::getenv("FAKE_DEFINITION");
            const std::string uri = target ? root + "/" + target : field(body, "uri");
            reply(id, "[{\"uri\":\"" + uri + "\",\"range\":{\"start\":{\"line\":2,\"character\":0},"
                      "\"end\":{\"line\":2,\"character\":3}}}]");
        } else if (method == "shutdown") {
            reply(id, "null");
        } else if (method == "exit") {
            return 0;
        }
    }
}
