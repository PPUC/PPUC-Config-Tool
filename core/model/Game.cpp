#include "model/Game.h"

#include <algorithm>
#include <cstdio>
#include <random>

#include "io/Json.h"

namespace ppucconfig::model {

using value::Value;

namespace {

uint64_t fnv1a(uint64_t hash, std::string_view bytes)
{
    for (const char c : bytes) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 0x100000001b3ull;
    }
    return hash;
}

} // namespace

const std::vector<KindInfo>& kinds()
{
    using K = ComponentKind;
    // Every kind keeps a few keys for the editor: whether it takes part, notes, and for wired
    // devices the cable colors and where it is on the playfield (fractions 0..1, as the wizard
    // and config-tool's Playfield X/Y have them).
    static const std::vector<KindInfo> table = {
        {K::Game, "game", "", "", {}, {}},
        // mount, busPosition, underside: where it is built in and its place on the RS485 bus
        // (model/BoardHardware.h), for the editor only.
        {K::Board, "board", "boards", "", {}, {"mount", "busPosition", "underside"}},
        {K::Switch, "switch", "switches", "board", {{"board", K::Board}}, {}},
        {K::Output, "output", "outputs", "board",
         {{"board", K::Board}, {"fastFlipSwitch", K::Switch}, {"stopSwitches", K::Switch, true}},
         {}},
        {K::PwmEffect, "pwmEffect", "pwmeffects", "output",
         {{"output", K::Output}, {"variants", K::Variant, true}}, {"variants"}},
        {K::LedString, "ledString", "ledstrings", "board", {{"board", K::Board}}, {}},
        // ledRole says which list of its string an LED is in: lamp, flasher, gi, or segment (an
        // LED a segment of the string describes, kept for its kind and never written).
        // variantNumber: the LED's number in the variants numberVariants names, in place of its
        // number (runtime/Variants.h), a custom game's own lamp where the ROM drives two by one.
        {K::Led, "led", "leds", "string",
         {{"string", K::LedString}, {"numberVariants", K::Variant, true}},
         {"ledRole", "ledKind", "variantNumber", "numberVariants"}},
        {K::LedEffect, "ledEffect", "ledeffects", "string",
         {{"string", K::LedString}, {"variants", K::Variant, true}}, {"variants"}},
        // pulseTime: config-tool's field, which its exporter never wrote.
        {K::SwitchMatrix, "switchMatrix", "switchmatrices", "board", {{"board", K::Board}},
         {"pulseTime"}},
        // opto: a light barrier, which a matrix switch says nothing of (a direct switch is one
        // by its board, an Opto_16); for the playfield's marker, never written.
        {K::MatrixSwitch, "matrixSwitch", "matrixswitches", "matrix",
         {{"matrix", K::SwitchMatrix}}, {"opto"}},
        {K::LampMatrix, "lampMatrix", "lampmatrices", "board", {{"board", K::Board}}, {"columns"}},
        {K::MatrixLamp, "matrixLamp", "matrixlamps", "matrix", {{"matrix", K::LampMatrix}}, {}},
        // A DIP switch is a ROM's setting: it belongs to a variant.
        {K::DipSwitch, "dipSwitch", "dipswitches", "variant", {{"variant", K::Variant}}, {}},
        // The variants a rule, a slide or an effect is in; none for all of them.
        // role: an effect beside the game (the ROM's or a custom game's), or a custom game's own
        // rule (runtime/Variants.h).
        {K::Rule, "rule", "rules", "", {{"variants", K::Variant, true}}, {"variants", "role"}},
        {K::Slide, "slide", "slides", "", {{"variants", K::Variant, true}}, {"variants"}},
        {K::Variant, "variant", "variants", "", {}, {"title"}},
    };
    return table;
}

const KindInfo& kindInfo(ComponentKind kind)
{
    for (const KindInfo& info : kinds()) {
        if (info.kind == kind) {
            return info;
        }
    }
    return kinds().front();
}

std::string_view kindName(ComponentKind kind)
{
    return kindInfo(kind).name;
}

text::Message kindNoun(ComponentKind kind)
{
    // The same words as kinds() has, marked for translation.
    switch (kind) {
    case ComponentKind::Game:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "game"));
    case ComponentKind::Board:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "board"));
    case ComponentKind::Switch:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "switch"));
    case ComponentKind::Output:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "output"));
    case ComponentKind::PwmEffect:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "pwmEffect"));
    case ComponentKind::LedString:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "ledString"));
    case ComponentKind::Led:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "led"));
    case ComponentKind::LedEffect:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "ledEffect"));
    case ComponentKind::SwitchMatrix:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "switchMatrix"));
    case ComponentKind::MatrixSwitch:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "matrixSwitch"));
    case ComponentKind::LampMatrix:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "lampMatrix"));
    case ComponentKind::MatrixLamp:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "matrixLamp"));
    case ComponentKind::DipSwitch:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "dipSwitch"));
    case ComponentKind::Rule:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "rule"));
    case ComponentKind::Slide:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "slide"));
    case ComponentKind::Variant:
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "variant"));
    }
    return text::literal(std::string(kindName(kind)));
}

std::optional<ComponentKind> kindFromName(std::string_view name)
{
    for (const KindInfo& info : kinds()) {
        if (info.name == name) {
            return info.kind;
        }
    }
    return std::nullopt;
}

std::string_view kindFolder(ComponentKind kind)
{
    return kindInfo(kind).folder;
}

bool isAuthoringKey(ComponentKind kind, std::string_view key)
{
    if (key == "enabled" || key == "notes" || key == "cableColors" || key == "playfield") {
        return true;
    }
    const KindInfo& info = kindInfo(kind);
    return std::find(info.authoringKeys.begin(), info.authoringKeys.end(), key) !=
           info.authoringKeys.end();
}

const ReferenceKey* referenceKey(ComponentKind kind, std::string_view key)
{
    for (const ReferenceKey& reference : kindInfo(kind).references) {
        if (reference.key == key) {
            return &reference;
        }
    }
    return nullptr;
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

std::vector<const Component*> Game::childrenOf(const std::string& parentId,
                                              ComponentKind kind) const
{
    std::vector<const Component*> result;
    const std::string_view parentKey = kindInfo(kind).parentKey;
    for (const Component& component : m_components) {
        if (component.kind != kind) {
            continue;
        }
        const Value* parent = component.fields.find(parentKey);
        if (parent && parent->isString() && parent->text() == parentId) {
            result.push_back(&component);
        }
    }
    return result;
}

bool Game::isActive(const Component& component) const
{
    const Component* current = &component;
    // Bounded: a project with a loop of parents is broken, not endless.
    for (int depth = 0; current && depth < 8; ++depth) {
        if (!isEnabled(current->fields)) {
            return false;
        }
        const std::string_view parentKey = kindInfo(current->kind).parentKey;
        const Value* parent = parentKey.empty() ? nullptr : current->fields.find(parentKey);
        current = parent && parent->isString() ? find(parent->text()) : nullptr;
    }
    return true;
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
    // Without a title, the ROM's name: the game's, or since variants the first variant's.
    auto romOf = [](const Value& fields) {
        const Value* ini = fields.find("ini");
        const Value* section = ini ? ini->find("Game") : nullptr;
        return section ? textField(*section, "Rom") : std::string();
    };
    if (title.empty()) {
        title = romOf(m_game.fields);
    }
    for (const Component& component : m_components) {
        if (!title.empty()) {
            break;
        }
        if (component.kind == ComponentKind::Variant) {
            title = romOf(component.fields);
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

bool boardHasSwitches(const Game& game, const Component& board)
{
    for (const Component* device : game.childrenOf(board.id, ComponentKind::Switch)) {
        if (isEnabled(device->fields)) {
            return true;
        }
    }
    for (const Component* matrix : game.childrenOf(board.id, ComponentKind::SwitchMatrix)) {
        for (const Component* device : game.childrenOf(matrix->id, ComponentKind::MatrixSwitch)) {
            if (isEnabled(device->fields)) {
                return true;
            }
        }
    }
    return false;
}

bool boardRefusesPolling(const Component& board)
{
    const Value* field = board.fields.find("pollEvents");
    return field && field->isScalar() && !field->toBool().value_or(true);
}

bool isVirtualBoard(const Component& board)
{
    const Value* field = board.fields.find("virtual");
    return field && field->toBool().value_or(false);
}

} // namespace ppucconfig::model
