#include "model/Sources.h"

#include <algorithm>

namespace ppucconfig::model {

using value::Value;

namespace {

constexpr std::pair<SourceKind, std::string_view> kKinds[] = {
    {SourceKind::Manual, "manual"},
    {SourceKind::RuleSheet, "rulesheet"},
    {SourceKind::Strategy, "strategy"},
    {SourceKind::Other, "other"},
};

} // namespace

std::string_view sourceKindName(SourceKind kind)
{
    for (const auto& [each, name] : kKinds) {
        if (each == kind) {
            return name;
        }
    }
    return "other";
}

SourceKind sourceKindOf(std::string_view name)
{
    for (const auto& [kind, each] : kKinds) {
        if (each == name) {
            return kind;
        }
    }
    return SourceKind::Other;
}

std::vector<Source> sources(const Game& game)
{
    std::vector<Source> result;
    const Value* list = game.game().fields.find(kSourcesField);
    if (!list || !list->isList()) {
        return result;
    }
    for (const Value& item : list->items()) {
        if (!item.isMap()) {
            continue;
        }
        Source source;
        source.kind = sourceKindOf(textField(item, "kind"));
        source.tag = textField(item, "tag");
        source.title = textField(item, "title");
        source.url = textField(item, "url");
        source.file = textField(item, "file");
        source.note = textField(item, "note");
        result.push_back(std::move(source));
    }
    return result;
}

std::optional<Value> sourcesValue(const std::vector<Source>& sources)
{
    if (sources.empty()) {
        return std::nullopt;
    }
    Value list = Value::list();
    for (const Source& source : sources) {
        Value item = Value::map();
        item.set("kind", Value::string(std::string(sourceKindName(source.kind))));
        // Only what is set, so that the project's file stays short.
        for (const auto& [key, text] : {std::pair{"tag", &source.tag},
                                        std::pair{"title", &source.title},
                                        std::pair{"url", &source.url},
                                        std::pair{"file", &source.file},
                                        std::pair{"note", &source.note}}) {
            if (!text->empty()) {
                item.set(key, Value::string(*text));
            }
        }
        list.push(std::move(item));
    }
    return list;
}

bool hasOriginalManual(const Game& game)
{
    const std::vector<Source> all = sources(game);
    return std::any_of(all.begin(), all.end(), [](const Source& source) {
        return source.kind == SourceKind::Manual && (!source.url.empty() || !source.file.empty());
    });
}

} // namespace ppucconfig::model
