#include "project/GitRemote.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <sstream>

#include "io/Utf8Path.h"
#include "io/Yaml.h"

namespace ppucconfig::project {

namespace {

std::string trimmed(const std::string& text)
{
    const std::size_t begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) {
        return {};
    }
    return text.substr(begin, text.find_last_not_of(" \t\r\n") - begin + 1);
}

// The folder with the repository's config: .git itself, or for a submodule or a linked worktree
// (.git is a file there) the one it names.
std::filesystem::path configFolder(const std::filesystem::path& repository)
{
    const std::filesystem::path git = repository / ".git";
    std::error_code code;
    if (std::filesystem::is_directory(git, code)) {
        return git;
    }
    const std::string text = trimmed(io::readTextFile(git).value_or(""));
    const std::string key = "gitdir:";
    if (text.compare(0, key.size(), key) != 0) {
        return {};
    }
    // An absolute path replaces the folder it is added to.
    const std::filesystem::path folder =
        repository / io::pathFromUtf8(trimmed(text.substr(key.size())));
    const std::string common = trimmed(io::readTextFile(folder / "commondir").value_or(""));
    return common.empty() ? folder : folder / io::pathFromUtf8(common);
}

std::string originIn(const std::string& config)
{
    std::istringstream lines(config);
    std::string line;
    bool origin = false;
    while (std::getline(lines, line)) {
        line = trimmed(line);
        if (!line.empty() && line.front() == '[') {
            origin = line == "[remote \"origin\"]";
            continue;
        }
        const std::size_t equals = line.find('=');
        if (origin && equals != std::string::npos && trimmed(line.substr(0, equals)) == "url") {
            return trimmed(line.substr(equals + 1));
        }
    }
    return {};
}

} // namespace

std::string webAddress(const std::string& remote)
{
    const std::string text = trimmed(remote);
    std::string rest;
    const std::size_t scheme = text.find("://");
    if (scheme != std::string::npos) {
        const std::string name = text.substr(0, scheme);
        if (name != "https" && name != "http" && name != "ssh" && name != "git") {
            return {};
        }
        rest = text.substr(scheme + 3);
        const std::size_t slash = rest.find('/');
        if (slash == std::string::npos) {
            return {};
        }
        std::string host = rest.substr(0, slash);
        const std::size_t user = host.rfind('@');
        if (user != std::string::npos) {
            host.erase(0, user + 1);
        }
        // The port of ssh is not the web page's.
        if (name == "ssh" || name == "git") {
            host = host.substr(0, host.find(':'));
        }
        rest = host + rest.substr(slash);
    } else {
        // user@host:owner/name, which a Windows path (C:\...) is not.
        const std::size_t user = text.find('@');
        const std::size_t colon = text.find(':');
        if (user == std::string::npos || colon == std::string::npos || colon < user) {
            return {};
        }
        rest = text.substr(user + 1, colon - user - 1) + "/" + text.substr(colon + 1);
    }
    rest = rest.substr(0, rest.find_first_of("?#"));
    while (!rest.empty() && rest.back() == '/') {
        rest.pop_back();
    }
    if (rest.size() > 4 && rest.compare(rest.size() - 4, 4, ".git") == 0) {
        rest.erase(rest.size() - 4);
    }
    const std::size_t slash = rest.find('/');
    const bool plain = std::none_of(rest.begin(), rest.end(), [](unsigned char c) {
        return std::isspace(c) || c == '"' || c == '<' || c == '>' || c == '\\' || c < 0x20;
    });
    if (!plain || slash == std::string::npos || slash == 0 || slash + 1 == rest.size()) {
        return {};
    }
    return "https://" + rest;
}

ProjectRepository projectRepository(const std::filesystem::path& projectFolder)
{
    ProjectRepository found;
    std::error_code code;
    std::filesystem::path folder = std::filesystem::absolute(projectFolder, code);
    if (code) {
        return found;
    }
    folder = folder.lexically_normal();
    while (!std::filesystem::exists(folder / ".git", code)) {
        const std::filesystem::path parent = folder.parent_path();
        if (parent.empty() || parent == folder) {
            return found;
        }
        folder = parent;
    }
    found.folder = folder;
    const std::filesystem::path config = configFolder(folder);
    if (!config.empty()) {
        found.webAddress = webAddress(originIn(io::readTextFile(config / "config").value_or("")));
    }
    return found;
}

} // namespace ppucconfig::project
