#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "model/BoardTypes.h"
#include "model/Game.h"
#include "model/Tier.h"
#include "value/Value.h"

namespace ppucconfig::model {

// The fields the editor knows of each kind: what they hold and what they accept. Labels and help
// texts are the window's (they are translated there); this is what the field means. Fields a
// component has that are not listed here are kept and shown as they are.

enum class FieldType {
    // A whole number in [min, max].
    Integer,
    Decimal,
    Text,
    // A flag written only when set: unset removes the key, as config-tool writes them.
    Flag,
    // A flag always written, true or false.
    Boolean,
    // One of `choices`; with `optional`, none (the key is removed).
    Choice,
    // The ID of a component of `target` (or of a matrix switch, for a switch); with `optional`,
    // none.
    Reference,
    ReferenceList,
    // A GPIO of the component's board, for a device of `use`.
    Port,
    // An LED color: RRGGBB, or WWRRGGBB on a string with white.
    Color,
    // Whole numbers, edited as "1, 2, 3": lamp numbers, GI strings, replay scores.
    IntegerList,
    // Text over several lines.
    LongText,
    // Words, edited as "white-red, black": a device's cable colors.
    TextList,
    // One to three colors (an LED effect's colors).
    ColorList,
    // Ranges of LEDs, edited as "0-9, 10-19": an LED string's segments, {number, from, to}.
    RangeList,
};

struct FieldSpec {
    // The key; a path with dots for the game's nested settings ("ioBoards.platform").
    std::string_view key;
    FieldType type = FieldType::Text;
    int64_t min = 0;
    int64_t max = 0;
    std::vector<std::string_view> choices = {};
    bool optional = false;
    ComponentKind target = ComponentKind::Switch;
    DeviceUse use = DeviceUse::Switch;
    // Not written to the runtime files.
    bool authoring = false;
    // The game's settings are shown on pages (the tree's "Tilt", "Ball Save", ...): the page a
    // game field is on, empty for the game's main page.
    std::string_view page = {};
    // A switch reference that may name a matrix switch too (game.yaml's switches; an output's
    // fast-flip switch has to be a direct one).
    bool matrixSwitches = false;
    // Edited by the kind's own editor (a slide's picture and markers), not as a form field.
    bool custom = false;
    // An integer whose values have names (an effect's mode): offered by name, written as the
    // number.
    std::vector<std::pair<int64_t, std::string_view>> named = {};
    // An 8-bit level (an output's power, an effect's intensity, a string's brightness): shown
    // and entered as 0 to 100 %, written as 0 to 255.
    bool percent = false;
    // A position counted from 1 for people (an LED's place on its string), kept and written to
    // io-boards.yaml from 0, as a port is shown by its label and written as its GPIO.
    bool oneBased = false;
    // Shown without `Show all settings` unless Expert (model/Tier.h).
    Tier tier = Tier::Optional;
    // Shown only while another field of the component (its key, with dots for the game's) has
    // one of the values, "" for not set; with shownUnless, while it has none of them. A field
    // hidden so keeps its value: what it says does not apply (fieldShown()).
    std::string_view shownWhen = {};
    std::vector<std::string_view> shownValues = {};
    bool shownUnless = false;
};

// An 8-bit level as a percentage and back; percentToByte(byteToPercent(b)) keeps every
// percentage it is given, and a byte that is not edited is not rewritten.
[[nodiscard]] inline int byteToPercent(int64_t level)
{
    return static_cast<int>((std::clamp<int64_t>(level, 0, 255) * 100 + 127) / 255);
}
[[nodiscard]] inline int64_t percentToByte(int percent)
{
    return (static_cast<int64_t>(std::clamp(percent, 0, 100)) * 255 + 50) / 100;
}

// The modes of an LED effect and of an output's effect, as libppuc names them
// (ResolveLedEffectMode, ResolvePwmEffectMode).
[[nodiscard]] const std::vector<std::pair<int64_t, std::string_view>>& ledEffectModes();
[[nodiscard]] const std::vector<std::pair<int64_t, std::string_view>>& pwmEffectModes();

// The pages of the machine's settings, in the tree's order: its part of ppuc.ini by task
// (displays, operation; model/IniPages.h), the playfield, the wiring and its shared files
// ("media"). The machine's own fields are on its page "machine".
[[nodiscard]] const std::vector<std::string_view>& gamePages();
// The pages of a variant's settings, the same way: game.yaml's blocks, the switch groups, the
// coil-GI mappings and its part of ppuc.ini (its packs, its displays, its sound and attract mode,
// its start menu card), its files.
[[nodiscard]] const std::vector<std::string_view>& variantPages();
// Those a variant of the engine shows ("pinmame" or "script").
[[nodiscard]] std::vector<std::string_view> variantPages(std::string_view engine);
// How much a page matters to a variant of the engine: a custom game's game flow is what it needs;
// for an original ROM, which runs tilt and ball save itself, those pages, the switch groups and
// the coil-GI mappings are an expert's.
[[nodiscard]] Tier variantPageTier(std::string_view engine, std::string_view page);
// The pages the tree shows for a variant: all with `all` (Show all settings), else all but the
// expert ones, unless an expert page has something set.
[[nodiscard]] std::vector<std::string_view> shownVariantPages(std::string_view engine,
                                                              const value::Value& fields,
                                                              bool all);

[[nodiscard]] const std::vector<FieldSpec>& fieldsOf(ComponentKind kind);
[[nodiscard]] const FieldSpec* fieldSpec(ComponentKind kind, std::string_view key);
// Whether the form shows the field for the component's fields: a field that depends on another
// (FieldSpec::shownWhen) only while that one says it applies.
[[nodiscard]] bool fieldShown(const FieldSpec& spec, const value::Value& fields);
// Whether other fields of the kind are shown by the field's value: a change to it changes the
// form.
[[nodiscard]] bool showsOtherFields(ComponentKind kind, std::string_view key);

// The platforms libppuc knows (src/PPUC.cpp), and the LED types it accepts.
[[nodiscard]] const std::vector<std::string_view>& platforms();
[[nodiscard]] const std::vector<std::string_view>& ledTypes();

// A field at a dotted path; nothing when a part of the path is missing.
[[nodiscard]] const value::Value* fieldAt(const value::Value& fields, std::string_view path);
// Sets the field at a dotted path, creating maps on the way; nothing removes it.
void setFieldAt(value::Value& fields, std::string_view path, std::optional<value::Value> value);

// The fields a new component of the kind starts with: what config-tool's forms and the wizard's
// defaults give a new device, a number one past the highest of its kind, and its parent.
// What `board` of a device names: a board, or for an LED string on the PPUC/CPU the machine itself,
// as the bus cable names its master (rs485.route).
[[nodiscard]] bool isOnCpu(const Game& game, const Component& device);
// The type of what a device is on, for the pins (BoardTypes.h): the board's type, or
// kCpuTypeName for the machine.
[[nodiscard]] std::string pinTypeName(const Component& board);

[[nodiscard]] value::Value newFields(const Game& game, ComponentKind kind,
                                     const std::string& parentId);

} // namespace ppucconfig::model
