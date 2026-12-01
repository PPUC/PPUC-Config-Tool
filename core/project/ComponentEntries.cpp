#include "project/ComponentEntries.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "io/Json.h"

namespace ppucconfig::project {

using model::Component;
using model::ComponentKind;
using value::Value;

namespace {

constexpr std::size_t kUuidLength = 36;

} // namespace

std::string hex(uint64_t number)
{
    char text[20];
    std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(number));
    return text;
}

std::optional<uint64_t> fromHex(const std::string& text)
{
    if (text.empty() || text.size() > 16 ||
        !std::all_of(text.begin(), text.end(),
                     [](unsigned char c) { return std::isxdigit(c) != 0; })) {
        return std::nullopt;
    }
    return std::stoull(text, nullptr, 16);
}

Value componentDocument(const Component& component)
{
    Value document = Value::map();
    document.set("id", Value::string(component.id));
    document.set("kind", Value::string(std::string(model::kindName(component.kind))));
    document.set("revision", Value::string(component.change.revision));
    document.set("author", Value::string(component.change.author));
    document.set("modified", Value::integer(component.change.modifiedMs));
    document.set("hash", Value::string(hex(component.change.hash)));
    document.set("fields", component.fields);
    return document;
}

std::optional<Component> componentFromDocument(const Value& document, std::string* error)
{
    const Value* kindValue = document.find("kind");
    const std::optional<ComponentKind> kind =
        kindValue ? model::kindFromName(kindValue->text()) : std::nullopt;
    const Value* id = document.find("id");
    if (!kind || !id || id->text().empty()) {
        *error = "a component without a kind or an ID";
        return std::nullopt;
    }
    Component component;
    component.kind = *kind;
    component.id = id->text();
    component.change.revision = model::textField(document, "revision");
    component.change.author = model::textField(document, "author");
    component.change.modifiedMs = model::intField(document, "modified");
    component.change.hash = fromHex(model::textField(document, "hash")).value_or(0);
    if (const Value* fields = document.find("fields"); fields && fields->isMap()) {
        component.fields = *fields;
    }
    return component;
}

std::string entryFolder(ComponentKind kind)
{
    return kind == ComponentKind::Game ? std::string("game/")
                                       : std::string(model::kindFolder(kind)) + "/";
}

void appendComponentEntries(std::vector<std::pair<std::string, std::string>>& entries,
                            const std::string& prefix, const Component& component)
{
    const std::string base = prefix + entryFolder(component.kind) + component.id;
    entries.emplace_back(base + ".json", io::writeJson(componentDocument(component)));
    for (const auto& [name, bytes] : component.attachments) {
        entries.emplace_back(base + "." + name, bytes);
    }
}

bool readComponentEntries(io::ZipReader& reader, const std::string& prefix,
                          const std::vector<std::string>& skip,
                          std::map<std::string, Component>& components,
                          std::vector<std::string>& messages, std::string* error)
{
    std::map<std::string, std::map<std::string, std::string>> attachments;
    for (const std::string& name : reader.entryNames()) {
        if (name.compare(0, prefix.size(), prefix) != 0 ||
            std::find(skip.begin(), skip.end(), name) != skip.end()) {
            continue;
        }
        const std::string file = name.substr(name.rfind('/') + 1);
        if (file.size() <= kUuidLength + 1 || file[kUuidLength] != '.') {
            messages.push_back("an entry the tool does not know was left out: " + name);
            continue;
        }
        const std::string id = file.substr(0, kUuidLength);
        const std::string suffix = file.substr(kUuidLength + 1);
        std::optional<std::string> bytes = reader.read(name);
        if (!bytes) {
            *error = reader.error();
            return false;
        }
        if (suffix != "json") {
            attachments[id][suffix] = std::move(*bytes);
            continue;
        }
        io::YamlParseResult parsed = io::parseJson(*bytes);
        std::string problem;
        std::optional<Component> component =
            parsed.error.empty() ? componentFromDocument(parsed.document, &problem)
                                 : std::nullopt;
        if (!component) {
            *error = name + " cannot be read: " + (parsed.error.empty() ? problem : parsed.error);
            return false;
        }
        components[component->id] = std::move(*component);
    }
    for (auto& [id, files] : attachments) {
        const auto it = components.find(id);
        if (it == components.end()) {
            messages.push_back("attachments of a component that is not there were left out: " +
                               id);
            continue;
        }
        it->second.attachments = std::move(files);
    }
    return true;
}

} // namespace ppucconfig::project
