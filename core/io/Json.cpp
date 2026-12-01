#include "io/Json.h"

#include <cstdio>
#include <sstream>

namespace ppucconfig::io {

using value::Value;

namespace {

void writeString(std::ostringstream& out, const std::string& text)
{
    out << '"';
    for (const char c : text) {
        switch (c) {
        case '"':
            out << "\\\"";
            break;
        case '\\':
            out << "\\\\";
            break;
        case '\n':
            out << "\\n";
            break;
        case '\r':
            out << "\\r";
            break;
        case '\t':
            out << "\\t";
            break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {
                char escaped[8];
                std::snprintf(escaped, sizeof(escaped), "\\u%04x",
                              static_cast<unsigned>(static_cast<unsigned char>(c)));
                out << escaped;
            } else {
                out << c;
            }
        }
    }
    out << '"';
}

void writeScalar(std::ostringstream& out, const Value& scalar)
{
    if (scalar.isString()) {
        writeString(out, scalar.text());
        return;
    }
    // A plain scalar read from YAML may be anything; only numbers and flags stay bare.
    if (scalar.toInteger() || scalar.toDouble()) {
        out << scalar.text();
        return;
    }
    if (const std::optional<bool> flag = scalar.toBool()) {
        out << (*flag ? "true" : "false");
        return;
    }
    writeString(out, scalar.text());
}

void writeValue(std::ostringstream& out, const Value& value, int indent)
{
    const std::string pad(static_cast<std::size_t>(indent + 2), ' ');
    const std::string closing(static_cast<std::size_t>(indent), ' ');
    switch (value.type()) {
    case Value::Type::Null:
        out << "null";
        return;
    case Value::Type::Scalar:
        writeScalar(out, value);
        return;
    case Value::Type::List:
        if (value.items().empty()) {
            out << "[]";
            return;
        }
        out << "[\n";
        for (std::size_t i = 0; i < value.items().size(); ++i) {
            out << pad;
            writeValue(out, value.items()[i], indent + 2);
            out << (i + 1 < value.items().size() ? ",\n" : "\n");
        }
        out << closing << ']';
        return;
    case Value::Type::Map:
        if (value.members().empty()) {
            out << "{}";
            return;
        }
        out << "{\n";
        for (std::size_t i = 0; i < value.members().size(); ++i) {
            out << pad;
            writeString(out, value.members()[i].first);
            out << ": ";
            writeValue(out, value.members()[i].second, indent + 2);
            out << (i + 1 < value.members().size() ? ",\n" : "\n");
        }
        out << closing << '}';
        return;
    }
}

} // namespace

std::string writeJson(const Value& document)
{
    std::ostringstream out;
    writeValue(out, document, 0);
    out << '\n';
    return out.str();
}

YamlParseResult parseJson(const std::string& text)
{
    return parseYaml(text);
}

} // namespace ppucconfig::io
