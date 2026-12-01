#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ppucconfig::value {

// A YAML document as the core sees it: maps keep their key order, scalars keep their text. The
// project and the runtime files are read into it and written from it (io/Yaml.h); the model
// (model/Project.h) is built on top and keeps every key it does not know in a Value of its own,
// so that a file written by hand, or by a newer version, loses nothing when the tool saves it.
//
// A scalar is text plus whether it was written as a string. A plain scalar ("23", "true",
// "Left Outlane") is typed by whoever reads it; a string scalar ('23') stays a string when
// written again, which is what keeps a description of "1" from turning into a number.
class Value {
public:
    enum class Type { Null, Scalar, List, Map };
    using Member = std::pair<std::string, Value>;

    Value() = default;

    // A plain scalar: numbers and booleans, written without quotes.
    [[nodiscard]] static Value plain(std::string text);
    // A string scalar: quoted when written if it would otherwise read as something else.
    [[nodiscard]] static Value string(std::string text);
    [[nodiscard]] static Value integer(int64_t number);
    [[nodiscard]] static Value boolean(bool flag);
    [[nodiscard]] static Value list();
    [[nodiscard]] static Value map();

    [[nodiscard]] Type type() const { return m_type; }
    [[nodiscard]] bool isNull() const { return m_type == Type::Null; }
    [[nodiscard]] bool isScalar() const { return m_type == Type::Scalar; }
    [[nodiscard]] bool isList() const { return m_type == Type::List; }
    [[nodiscard]] bool isMap() const { return m_type == Type::Map; }

    // Scalars.
    [[nodiscard]] const std::string& text() const { return m_text; }
    [[nodiscard]] bool isString() const { return m_isString; }
    // The scalar as a number or a flag; nothing when it is not one (or not a scalar).
    [[nodiscard]] std::optional<int64_t> toInteger() const;
    [[nodiscard]] std::optional<double> toDouble() const;
    [[nodiscard]] std::optional<bool> toBool() const;

    // Lists.
    void push(Value item);
    [[nodiscard]] const std::vector<Value>& items() const { return m_items; }
    [[nodiscard]] std::vector<Value>& items() { return m_items; }

    // Maps. set() replaces a member of the same key in place, or appends it.
    Value& set(std::string_view key, Value value);
    [[nodiscard]] const Value* find(std::string_view key) const;
    [[nodiscard]] Value* find(std::string_view key);
    bool remove(std::string_view key);
    [[nodiscard]] const std::vector<Member>& members() const { return m_members; }
    [[nodiscard]] std::vector<Member>& members() { return m_members; }

    // An empty list or map, or null.
    [[nodiscard]] bool isEmpty() const;

    // Same structure and the same scalar text. Whether a scalar was quoted does not count:
    // 23 and '23' are the same text, and the runtime reads both.
    friend bool operator==(const Value& a, const Value& b);

private:
    Type m_type = Type::Null;
    std::string m_text;
    bool m_isString = false;
    std::vector<Value> m_items;
    std::vector<Member> m_members;
};

// Whether a plain scalar with this text would be read as something other than a string (a
// number, a flag, null) or could not be written plain at all. A string scalar with such text is
// written quoted.
[[nodiscard]] bool needsQuotes(std::string_view text);

} // namespace ppucconfig::value
