#include "model/Game.h"

#include <array>
#include <cstdio>
#include <random>

#include "io/Json.h"

namespace ppucconfig::model {

using value::Value;

namespace {

struct KindInfo {
    ComponentKind kind;
    std::string_view name;
    std::string_view folder;
};

constexpr std::array<KindInfo, 6> kKinds = {{
    {ComponentKind::Game, "game", ""},
    {ComponentKind::Board, "board", "boards"},
    {ComponentKind::Switch, "switch", "switches"},
    {ComponentKind::Output, "output", "outputs"},
    {ComponentKind::LedString, "ledString", "ledstrings"},
    {ComponentKind::Rule, "rule", "rules"},
}};

uint64_t fnv1a(uint64_t hash, std::string_view bytes)
{
    for (const char c : bytes) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 0x100000001b3ull;
    }
    return hash;
}

} // namespace

std::string_view kindName(ComponentKind kind)
{
    for (const KindInfo& info : kKinds) {
        if (info.kind == kind) {
            return info.name;
        }
    }
    return {};
}

std::optional<ComponentKind> kindFromName(std::string_view name)
{
    for (const KindInfo& info : kKinds) {
        if (info.name == name) {
            return info.kind;
        }
    }
    return std::nullopt;
}

std::string_view kindFolder(ComponentKind kind)
{
    for (const KindInfo& info : kKinds) {
        if (info.kind == kind) {
            return info.folder;
        }
    }
    return {};
}

bool isAuthoringKey(std::string_view key)
{
    return key == "enabled" || key == "role" || key == "cableColors" || key == "playfield" ||
           key == "notes";
}

bool isReferenceKey(ComponentKind kind, std::string_view key)
{
    switch (kind) {
    case ComponentKind::Switch:
    case ComponentKind::LedString:
        return key == "board";
    case ComponentKind::Output:
        return key == "board" || key == "fastFlipSwitch" || key == "stopSwitches";
    default:
        return false;
    }
}

Game::Game()
{
    m_projectId = newUuid();
    m_game.kind = ComponentKind::Game;
    m_game.id = newUuid();
}

std::vector<const Component*> Game::ofKind(ComponentKind kind) const
{
    std::vector<const Component*> result;
    for (const Component& component : m_components) {
        if (component.kind == kind) {
            result.push_back(&component);
        }
    }
    return result;
}

const Component* Game::find(std::string_view id) const
{
    if (m_game.id == id) {
        return &m_game;
    }
    for (const Component& component : m_components) {
        if (component.id == id) {
            return &component;
        }
    }
    return nullptr;
}

Component* Game::find(std::string_view id)
{
    return const_cast<Component*>(static_cast<const Game*>(this)->find(id));
}

Component& Game::add(ComponentKind kind, Value fields, std::string id)
{
    Component component;
    component.kind = kind;
    component.id = id.empty() ? newUuid() : std::move(id);
    component.fields = std::move(fields);
    m_components.push_back(std::move(component));
    return m_components.back();
}

std::string Game::title() const
{
    std::string title = textField(m_game.fields, "title");
    if (title.empty()) {
        if (const Value* ini = m_game.fields.find("ini")) {
            if (const Value* section = ini->find("Game")) {
                title = textField(*section, "Rom");
            }
        }
    }
    return title;
}

std::string newUuid()
{
    static std::mt19937_64 generator{std::random_device{}()};
    std::uniform_int_distribution<uint64_t> distribution;
    uint64_t high = distribution(generator);
    uint64_t low = distribution(generator);
    // Version 4, variant 1.
    high = (high & 0xffffffffffff0fffull) | 0x0000000000004000ull;
    low = (low & 0x3fffffffffffffffull) | 0x8000000000000000ull;
    char text[40];
    std::snprintf(text, sizeof(text), "%08x-%04x-%04x-%04x-%012llx",
                  static_cast<unsigned>(high >> 32), static_cast<unsigned>((high >> 16) & 0xffff),
                  static_cast<unsigned>(high & 0xffff), static_cast<unsigned>(low >> 48),
                  static_cast<unsigned long long>(low & 0xffffffffffffull));
    return text;
}

uint64_t contentHash(const Component& component)
{
    uint64_t hash = 0xcbf29ce484222325ull;
    hash = fnv1a(hash, kindName(component.kind));
    hash = fnv1a(hash, io::writeJson(component.fields));
    for (const auto& [name, bytes] : component.attachments) {
        hash = fnv1a(hash, name);
        hash = fnv1a(hash, std::string_view("\0", 1));
        hash = fnv1a(hash, bytes);
    }
    return hash;
}

int64_t intField(const Value& fields, std::string_view key, int64_t fallback)
{
    const Value* field = fields.find(key);
    if (!field) {
        return fallback;
    }
    return field->toInteger().value_or(fallback);
}

std::string textField(const Value& fields, std::string_view key)
{
    const Value* field = fields.find(key);
    return field && field->isScalar() ? field->text() : std::string();
}

bool isEnabled(const Value& fields)
{
    const Value* field = fields.find("enabled");
    return !field || field->toBool().value_or(true);
}

} // namespace ppucconfig::model
