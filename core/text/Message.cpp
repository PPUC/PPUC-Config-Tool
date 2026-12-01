#include "text/Message.h"

namespace ppucconfig::text {

Message literal(std::string text)
{
    Message result;
    result.pattern = std::move(text);
    result.literal = true;
    return result;
}

std::string fill(std::string_view pattern, const std::vector<std::string>& args)
{
    std::string out;
    out.reserve(pattern.size());
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        const char c = pattern[i];
        if (c == '%' && i + 1 < pattern.size() && pattern[i + 1] >= '1' && pattern[i + 1] <= '9') {
            const auto index = static_cast<std::size_t>(pattern[i + 1] - '1');
            if (index < args.size()) {
                out += args[index];
                ++i;
                continue;
            }
        }
        out += c;
    }
    return out;
}

std::string render(const Message& message)
{
    if (message.literal) {
        return message.pattern;
    }
    std::vector<std::string> args;
    args.reserve(message.args.size());
    for (const Message& arg : message.args) {
        args.push_back(render(arg));
    }
    return fill(message.pattern, args);
}

std::vector<std::string> render(const std::vector<Message>& messages)
{
    std::vector<std::string> result;
    result.reserve(messages.size());
    for (const Message& message : messages) {
        result.push_back(render(message));
    }
    return result;
}

namespace {

Message joined(const std::vector<Message>& items, const char* pattern)
{
    if (items.empty()) {
        return literal({});
    }
    Message result = items.front();
    for (std::size_t i = 1; i < items.size(); ++i) {
        result = message(pattern, std::move(result), items[i]);
    }
    return result;
}

} // namespace

Message orList(const std::vector<Message>& items)
{
    return joined(items, QT_TRANSLATE_NOOP("ppucconfig::core", "%1 or %2"));
}

Message andList(const std::vector<Message>& items)
{
    return joined(items, QT_TRANSLATE_NOOP("ppucconfig::core", "%1 and %2"));
}

void add(std::vector<std::string>& english, std::vector<Message>& messages, Message message)
{
    english.push_back(render(message));
    messages.push_back(std::move(message));
}

} // namespace ppucconfig::text
