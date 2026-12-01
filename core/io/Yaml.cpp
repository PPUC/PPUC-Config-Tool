#include "io/Yaml.h"

#include <fstream>
#include <sstream>
#include <system_error>

#include <yaml-cpp/yaml.h>

namespace ppucconfig::io {

using value::Value;

namespace {

Value fromNode(const YAML::Node& node)
{
    switch (node.Type()) {
    case YAML::NodeType::Undefined:
    case YAML::NodeType::Null:
        return {};
    case YAML::NodeType::Scalar:
        // yaml-cpp tags a plain scalar "?" and a quoted one "!".
        return node.Tag() == "!" ? Value::string(node.Scalar()) : Value::plain(node.Scalar());
    case YAML::NodeType::Sequence: {
        Value list = Value::list();
        for (const YAML::Node& item : node) {
            list.push(fromNode(item));
        }
        return list;
    }
    case YAML::NodeType::Map: {
        Value map = Value::map();
        for (const auto& member : node) {
            map.set(member.first.Scalar(), fromNode(member.second));
        }
        return map;
    }
    }
    return {};
}

std::string quoted(const std::string& text)
{
    if (text.find('\n') != std::string::npos) {
        // Double quotes, the only YAML quoting that can carry a line break on one line.
        std::string out = "\"";
        for (const char c : text) {
            switch (c) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                out += c;
            }
        }
        return out + "\"";
    }
    std::string out = "'";
    for (const char c : text) {
        out += c;
        if (c == '\'') {
            out += '\'';
        }
    }
    return out + "'";
}

std::string scalarText(const Value& scalar)
{
    if (scalar.isString() && value::needsQuotes(scalar.text())) {
        return quoted(scalar.text());
    }
    // A plain scalar from a file was plain there, so it can be written plain again. One made by
    // the tool (Value::plain) is a number or a flag.
    if (!scalar.isString() && scalar.text().empty()) {
        return "''";
    }
    if (!scalar.isString() && scalar.text().find('\n') != std::string::npos) {
        return quoted(scalar.text());
    }
    return scalar.text();
}

std::string keyText(const std::string& key)
{
    const Value scalar = Value::plain(key);
    if (scalar.toInteger()) {
        return key;
    }
    return value::needsQuotes(key) ? quoted(key) : key;
}

// A value written after "key:" or "- " on the same line, when it fits there.
bool isInline(const Value& value)
{
    return value.isNull() || value.isScalar() || value.isEmpty();
}

std::string inlineText(const Value& value)
{
    switch (value.type()) {
    case Value::Type::Null:
        return "~";
    case Value::Type::Scalar:
        return scalarText(value);
    case Value::Type::List:
        return "[]";
    case Value::Type::Map:
        return "{}";
    }
    return "~";
}

void writeBlock(std::ostringstream& out, const Value& value, int indent);

void writeMapMembers(std::ostringstream& out, const Value& map, int indent, bool firstInline)
{
    bool first = true;
    for (const Value::Member& member : map.members()) {
        if (!(first && firstInline)) {
            out << std::string(static_cast<std::size_t>(indent), ' ');
        }
        first = false;
        out << keyText(member.first) << ':';
        if (isInline(member.second)) {
            out << ' ' << inlineText(member.second) << '\n';
        } else {
            out << '\n';
            // Lists sit at the key's own indentation, as config-tool writes them and as most
            // hand-written files in the stack do; maps one level deeper.
            writeBlock(out, member.second, member.second.isList() ? indent + 2 : indent + 2);
        }
    }
}

void writeBlock(std::ostringstream& out, const Value& value, int indent)
{
    const std::string pad(static_cast<std::size_t>(indent), ' ');
    if (value.isMap()) {
        writeMapMembers(out, value, indent, false);
        return;
    }
    if (value.isList()) {
        for (const Value& item : value.items()) {
            out << pad << "- ";
            if (isInline(item)) {
                out << inlineText(item) << '\n';
            } else if (item.isMap()) {
                writeMapMembers(out, item, indent + 2, true);
            } else {
                out << '\n';
                writeBlock(out, item, indent + 2);
            }
        }
        return;
    }
    out << pad << inlineText(value) << '\n';
}

} // namespace

YamlParseResult parseYaml(const std::string& text)
{
    YamlParseResult result;
    try {
        result.document = fromNode(YAML::Load(text));
    } catch (const YAML::Exception& exception) {
        std::ostringstream message;
        message << "line " << (exception.mark.line + 1) << ", column "
                << (exception.mark.column + 1) << ": " << exception.msg;
        result.error = message.str();
    }
    return result;
}

YamlParseResult readYamlFile(const std::filesystem::path& path)
{
    const std::optional<std::string> text = readTextFile(path);
    if (!text) {
        return {{}, "cannot read " + path.string()};
    }
    YamlParseResult result = parseYaml(*text);
    if (!result.error.empty()) {
        result.error = path.string() + ", " + result.error;
    }
    return result;
}

std::string writeYaml(const Value& document, const std::string& header)
{
    std::ostringstream out;
    if (!header.empty()) {
        std::istringstream lines(header);
        std::string line;
        while (std::getline(lines, line)) {
            out << (line.empty() ? "#" : "# " + line) << '\n';
        }
    }
    if (isInline(document)) {
        out << inlineText(document) << '\n';
    } else {
        writeBlock(out, document, 0);
    }
    return out.str();
}

std::optional<std::string> readTextFile(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

bool writeTextFile(const std::filesystem::path& path, const std::string& text,
                   std::string* error)
{
    std::filesystem::path temporary = path;
    temporary += ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) {
                *error = "cannot write " + temporary.string();
            }
            return false;
        }
        out << text;
        out.close();
        if (!out) {
            if (error) {
                *error = "cannot write " + temporary.string();
            }
            return false;
        }
    }
    std::error_code code;
    std::filesystem::rename(temporary, path, code);
    if (code) {
        std::filesystem::remove(temporary, code);
        if (error) {
            *error = "cannot replace " + path.string();
        }
        return false;
    }
    return true;
}

} // namespace ppucconfig::io
