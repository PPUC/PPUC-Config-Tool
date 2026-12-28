#include "model/Lamps.h"

#include <algorithm>

namespace ppucconfig::model {

using value::Value;

namespace {

std::optional<int64_t> numberAt(const Value& fields, std::string_view key)
{
    const Value* field = fields.find(key);
    return field ? field->toInteger() : std::nullopt;
}

bool flagAt(const Value& fields, std::string_view key)
{
    const Value* field = fields.find(key);
    return field && field->toBool().value_or(false);
}

} // namespace

const std::vector<std::string_view>& mixedLampKeys()
{
    static const std::vector<std::string_view> keys = {"red", "green", "blue"};
    return keys;
}

bool mixesLamps(const Value& led)
{
    const std::vector<std::string_view>& keys = mixedLampKeys();
    return std::any_of(keys.begin(), keys.end(), [&led](std::string_view key) {
        const Value* field = led.find(key);
        return field && field->isScalar() && !field->text().empty();
    });
}

bool mixesColors(const Value& led)
{
    return mixesLamps(led) && flagAt(led, "mixColors");
}

int64_t firstLamp(const Value& led, int64_t fallback)
{
    if (mixesLamps(led)) {
        for (const std::string_view key : mixedLampKeys()) {
            if (const std::optional<int64_t> number = numberAt(led, key)) {
                return *number;
            }
        }
        return fallback;
    }
    return numberAt(led, "number").value_or(fallback);
}

std::string lampText(const Value& led)
{
    if (!mixesLamps(led)) {
        return std::to_string(firstLamp(led));
    }
    std::string text;
    for (const std::string_view key : mixedLampKeys()) {
        const std::optional<int64_t> number = numberAt(led, key);
        text += (key == mixedLampKeys().front() ? "" : "/") +
                (number ? std::to_string(*number) : std::string("?"));
    }
    return text;
}

std::vector<int64_t> lampsOf(const Component& component)
{
    std::vector<int64_t> lamps;
    const auto add = [&](std::string_view key) {
        if (const std::optional<int64_t> number = numberAt(component.fields, key)) {
            lamps.push_back(*number);
        }
    };
    if (component.kind == ComponentKind::Led) {
        const std::string role = textField(component.fields, "ledRole");
        if (!role.empty() && role != "lamp") {
            return lamps;
        }
        if (mixesLamps(component.fields)) {
            for (const std::string_view key : mixedLampKeys()) {
                add(key);
            }
        } else {
            add("number");
        }
    } else if (component.kind == ComponentKind::MatrixLamp ||
               (component.kind == ComponentKind::Output &&
                textField(component.fields, "type") == "lamp")) {
        add("number");
    }
    return lamps;
}

bool isGiOutput(const Component& component)
{
    return component.kind == ComponentKind::Output && textField(component.fields, "type") == "gi";
}

} // namespace ppucconfig::model
