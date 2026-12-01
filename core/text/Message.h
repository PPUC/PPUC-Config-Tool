#pragma once

#include <concepts>
#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// Marks a pattern for lupdate, which reads the sources as text and finds the macro by its name.
// The core has no Qt, so here it is the pattern itself; in a file that includes Qt first, Qt's
// own definition (the same) is used.
#ifndef QT_TRANSLATE_NOOP
#define QT_TRANSLATE_NOOP(scope, x) x
#endif

namespace ppucconfig::text {

// The texts the core writes for people (issues, undo labels, import notes, the wizard's
// errors) are kept twice: rendered in English, for the CLI, the tests and the logs, and as a
// Message, which the window translates (app/Translations.h, translated()) before it fills in
// the arguments. Every pattern is marked with QT_TRANSLATE_NOOP in this context.
inline constexpr const char* kContext = "ppucconfig::core";

// A text in English with the placeholders %1 to %9, Qt's QString::arg convention, and what
// goes into them. An argument is data (a name, a number, a file, Lua's own error), which is
// never translated, or a message of its own (a kind's name, a list joined with "or"), which is.
// Patterns are whole sentences, so that a translation can put the arguments where its language
// wants them.
struct Message {
    std::string pattern;
    std::vector<Message> args;
    // Data, shown as it is: the pattern is the text, and it has no placeholders.
    bool literal = false;

    [[nodiscard]] bool empty() const { return pattern.empty(); }
};

// Data as an argument.
[[nodiscard]] Message literal(std::string text);

// The placeholders %1 to %9 of `pattern` filled with `args`, in one pass: a "%" in an argument
// stays as it is. A placeholder without an argument, and a "%" followed by anything else, stay
// as they are. Only one digit is read: "%10" is the first argument followed by "0", so a
// pattern has at most nine placeholders.
[[nodiscard]] std::string fill(std::string_view pattern, const std::vector<std::string>& args);

// The message in English.
[[nodiscard]] std::string render(const Message& message);
[[nodiscard]] std::vector<std::string> render(const std::vector<Message>& messages);

namespace detail {

template <typename T>
Message argument(T&& value)
{
    using Plain = std::remove_cvref_t<T>;
    if constexpr (std::is_same_v<Plain, Message>) {
        return std::forward<T>(value);
    } else if constexpr (std::is_same_v<Plain, bool>) {
        static_assert(!std::is_same_v<Plain, bool>, "a flag is no argument of a message");
        return {};
    } else if constexpr (std::is_integral_v<Plain>) {
        return literal(std::to_string(value));
    } else {
        return literal(std::string(std::forward<T>(value)));
    }
}

} // namespace detail

// A message from its pattern and arguments: strings, numbers and other messages.
template <typename... Args>
[[nodiscard]] Message message(std::string pattern, Args&&... args)
{
    Message result;
    result.pattern = std::move(pattern);
    result.args.reserve(sizeof...(Args));
    (result.args.push_back(detail::argument(std::forward<Args>(args))), ...);
    return result;
}

// The messages joined into one, "a or b or c" in English: the joining word is a message too.
[[nodiscard]] Message orList(const std::vector<Message>& items);
[[nodiscard]] Message andList(const std::vector<Message>& items);

// Adds the message to a list kept twice: in English and as messages.
void add(std::vector<std::string>& english, std::vector<Message>& messages, Message message);

} // namespace ppucconfig::text
