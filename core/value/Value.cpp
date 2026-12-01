#include "value/Value.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdlib>

namespace ppucconfig::value {

Value Value::plain(std::string text)
{
    Value value;
    value.m_type = Type::Scalar;
    value.m_text = std::move(text);
    return value;
}

Value Value::string(std::string text)
{
    Value value = plain(std::move(text));
    value.m_isString = true;
    return value;
}

Value Value::integer(int64_t number)
{
    return plain(std::to_string(number));
}

Value Value::boolean(bool flag)
{
    return plain(flag ? "true" : "false");
}

Value Value::list()
{
    Value value;
    value.m_type = Type::List;
    return value;
}

Value Value::map()
{
    Value value;
    value.m_type = Type::Map;
    return value;
}

std::optional<int64_t> Value::toInteger() const
{
    if (m_type != Type::Scalar || m_text.empty()) {
        return std::nullopt;
    }
    const char* first = m_text.data();
    const char* last = first + m_text.size();
    if (*first == '+') {
        ++first;
    }
    int64_t number = 0;
    const auto [end, error] = std::from_chars(first, last, number);
    if (error != std::errc() || end != last) {
        return std::nullopt;
    }
    return number;
}

std::optional<double> Value::toDouble() const
{
    if (m_type != Type::Scalar || m_text.empty()) {
        return std::nullopt;
    }
    // strtod rather than from_chars: the floating point overload is missing from the oldest
    // standard libraries the tool is built with (Apple clang before 16).
    char* end = nullptr;
    const double number = std::strtod(m_text.c_str(), &end);
    if (end != m_text.c_str() + m_text.size()) {
        return std::nullopt;
    }
    return number;
}

std::optional<bool> Value::toBool() const
{
    if (m_type != Type::Scalar) {
        return std::nullopt;
    }
    // The spellings yaml-cpp accepts as a bool, which is what libppuc and ppuc read them with.
    std::string lower = m_text;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lower == "true" || lower == "yes" || lower == "on" || lower == "y") {
        return true;
    }
    if (lower == "false" || lower == "no" || lower == "off" || lower == "n") {
        return false;
    }
    return std::nullopt;
}

void Value::push(Value item)
{
    if (m_type == Type::Null) {
        m_type = Type::List;
    }
    m_items.push_back(std::move(item));
}

Value& Value::set(std::string_view key, Value value)
{
    if (m_type == Type::Null) {
        m_type = Type::Map;
    }
    for (Member& member : m_members) {
        if (member.first == key) {
            member.second = std::move(value);
            return member.second;
        }
    }
    m_members.emplace_back(std::string(key), std::move(value));
    return m_members.back().second;
}

const Value* Value::find(std::string_view key) const
{
    for (const Member& member : m_members) {
        if (member.first == key) {
            return &member.second;
        }
    }
    return nullptr;
}

Value* Value::find(std::string_view key)
{
    for (Member& member : m_members) {
        if (member.first == key) {
            return &member.second;
        }
    }
    return nullptr;
}

bool Value::remove(std::string_view key)
{
    const auto it = std::find_if(m_members.begin(), m_members.end(),
                                 [key](const Member& member) { return member.first == key; });
    if (it == m_members.end()) {
        return false;
    }
    m_members.erase(it);
    return true;
}

bool Value::isEmpty() const
{
    switch (m_type) {
    case Type::Null:
        return true;
    case Type::Scalar:
        return false;
    case Type::List:
        return m_items.empty();
    case Type::Map:
        return m_members.empty();
    }
    return true;
}

bool operator==(const Value& a, const Value& b)
{
    if (a.m_type != b.m_type) {
        return false;
    }
    switch (a.m_type) {
    case Value::Type::Null:
        return true;
    case Value::Type::Scalar:
        return a.m_text == b.m_text;
    case Value::Type::List:
        return a.m_items == b.m_items;
    case Value::Type::Map:
        return a.m_members == b.m_members;
    }
    return false;
}

bool needsQuotes(std::string_view text)
{
    if (text.empty()) {
        return true;
    }
    const Value scalar = Value::plain(std::string(text));
    if (scalar.toInteger() || scalar.toDouble() || scalar.toBool()) {
        return true;
    }
    if (text == "~" || text == "null" || text == "Null" || text == "NULL") {
        return true;
    }
    // Leading or trailing blanks, and characters that start YAML syntax at the front.
    if (std::isspace(static_cast<unsigned char>(text.front())) ||
        std::isspace(static_cast<unsigned char>(text.back()))) {
        return true;
    }
    static constexpr std::string_view kIndicators = "-?:,[]{}#&*!|>'\"%@`";
    if (kIndicators.find(text.front()) != std::string_view::npos) {
        return true;
    }
    // ": " and " #" inside a plain scalar end it or start a comment.
    return text.find(": ") != std::string_view::npos ||
           text.find(" #") != std::string_view::npos ||
           text.find('\n') != std::string_view::npos || text.back() == ':';
}

} // namespace ppucconfig::value
