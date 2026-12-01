#include "io/Ini.h"

#include <sstream>

namespace ppucconfig::io {

using value::Value;

namespace {

std::string trimmed(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(" \t\r");
    return text.substr(first, last - first + 1);
}

} // namespace

Value parseIni(const std::string& text)
{
    Value sections = Value::map();
    std::string section;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        line = trimmed(line);
        if (line.empty() || line.front() == ';' || line.front() == '#') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            section = trimmed(line.substr(1, line.size() - 2));
            if (!sections.find(section)) {
                sections.set(section, Value::map());
            }
            continue;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string::npos) {
            continue;
        }
        Value* target = sections.find(section);
        if (!target) {
            target = &sections.set(section, Value::map());
        }
        target->set(trimmed(line.substr(0, equals)),
                    Value::string(trimmed(line.substr(equals + 1))));
    }
    return sections;
}

std::string writeIni(const Value& sections)
{
    std::ostringstream out;
    bool first = true;
    for (const Value::Member& section : sections.members()) {
        if (section.second.isEmpty()) {
            continue;
        }
        // A blank line between sections, none after the last, as config-tool writes it.
        if (!first) {
            out << '\n';
        }
        first = false;
        if (!section.first.empty()) {
            out << '[' << section.first << "]\n";
        }
        for (const Value::Member& key : section.second.members()) {
            out << key.first << '=' << (key.second.isScalar() ? key.second.text() : "") << '\n';
        }
    }
    return out.str();
}

} // namespace ppucconfig::io
