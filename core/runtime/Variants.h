#pragma once

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "model/Game.h"
#include "text/Message.h"
#include "value/Value.h"

namespace ppucconfig::runtime {

// One machine, several games (docs/VARIANTS.md). The game component is the machine: boards,
// devices, wiring and the machine's settings. A variant (ComponentKind::Variant) is one game the
// machine runs, the original ROM or a custom game, with the settings that are the game's. Its
// fields are keyed as the game's are (kGameIni, kGameGameYaml, kGameIoBoards), so that the
// game folder of a variant is the machine with the variant's fields laid over it
// (resolveVariant()); DIP switches belong to a variant, rules and board effects to the variants
// they name (none: all of them).

// Whether a ppuc.ini key is a game's (the ROM, its packs, the start menu's card, its sound and
// speech, its attract mode) rather than the machine's (the serial line, the boards' timing, the
// screens, the sound card).
[[nodiscard]] bool isVariantIniKey(std::string_view section, std::string_view key);
// The keys of io-boards.yaml's top level that are a game's: the switch groups, the coil-GI
// mappings and the mechs, which follow a ROM's numbers.
[[nodiscard]] const std::vector<std::string>& variantIoBoardsKeys();

// A variant's own files of the game folder (its ROM and packs, its scoreboard, a translite of its
// own) are project media under this folder and the variant's ID: saved with the project, never in
// another variant's game folder. resolveVariant() puts them at their place in the game folder,
// over the machine's file of the same name.
inline constexpr const char* kVariantFilesFolder = "project/media/variants/";
[[nodiscard]] std::string variantFilesPrefix(const std::string& variantId);
// The project's kit add-ons (project/KitAddons.h) are project media under this folder and their
// name; resolveVariant() puts those the variant names (gameYaml.kitAddons) into its game folder
// at addons/<name>/.
inline constexpr const char* kKitAddonsFolder = "project/media/addons/";
// Whether a file of a game folder is a game's rather than the machine's: PinMAME's (the ROM, its
// NVRAM, AltSound, colorization), the PUP pack, a B2S backglass, the scoreboard.
[[nodiscard]] bool isGameFile(const std::string& path);

// A variant's list of the machine's shared files it leaves out of its game folder, by their
// paths there ("translite-on.png", "music/theme.mp3"). The machine's files are a pool every
// variant takes from; a variant's own file of the same name takes the place of a shared one.
inline constexpr const char* kExcludeFiles = "excludeFiles";
[[nodiscard]] std::set<std::string> excludedFiles(const model::Game& game,
                                                  const std::string& variantId);

// The project's variants, in order.
[[nodiscard]] std::vector<const model::Component*> variants(const model::Game& game);
// The variant the project file's game folder and a plain export are made of: the first enabled
// one, else the first; nullptr when there is none.
[[nodiscard]] const model::Component* defaultVariant(const model::Game& game);
// Whether a component takes part in the variant: a DIP switch of it, a rule, a slide or an effect
// that names it or names none. Everything else is the machine's and always does.
[[nodiscard]] bool inVariant(const model::Component& component, const std::string& variantId);

// The number an LED has in the variant when the variant gives it one of its own: its
// variantNumber when numberVariants names the variant. The machine's number is the ROM's, and an
// original game may drive two devices by one lamp (Dirty Harry's two upper jets by lamp 84); a
// custom game can light them apart, by a number the ROM never drives. nullopt: the LED's number.
[[nodiscard]] std::optional<int64_t> variantNumber(const model::Component& led,
                                                   const std::string& variantId);

// The game of one variant, as the generator and the checks take it: the machine's fields with
// the variant's laid over them, the DIP switches, rules and effects of the variant, its LED
// numbers (variantNumber()), no variants.
// A game without variants comes back as it is, without its variant keys' owners.
[[nodiscard]] model::Game resolveVariant(const model::Game& game, const std::string& variantId);
// The game the generator and the checks take for a project: its default variant resolved, or
// the game itself when it has no variant.
[[nodiscard]] model::Game resolveDefault(const model::Game& game);

// Makes a game that has no variant yet into a machine with one: the game's settings that are a
// variant's move into a new variant (the ROM's, or a custom game's when the engine is script),
// and the DIP switches become its. Called on everything that makes a game: an import, an older
// project file, a new game. Its ID, or the existing default variant's.
std::string ensureVariant(model::Game& game);

// Takes the path settings the package's layout implies (model::isObsoleteIniKey) out of the
// machine's and every variant's ppuc.ini: [Paths] Rom into [Game] Rom and [Paths] Serial into the
// machine's serial port where those are not set, the others dropped. What had a value is said.
// `removed`, when given, says whether anything was taken out, a key without a value too.
[[nodiscard]] std::vector<text::Message> dropObsoleteIniKeys(model::Game& game,
                                                             bool* removed = nullptr);

// A rule is an effect, which runs beside any game (LED shows, PUP triggers, the interceptor), or
// a custom game's own rule ("game"), which runs only where the script engine does.
inline constexpr const char* kRuleEffect = "effect";
inline constexpr const char* kRuleGame = "game";
[[nodiscard]] std::string ruleRole(const model::Component& rule);
// Whether the rule runs in the variant: it names it or none, and a game rule only in a custom
// game.
[[nodiscard]] bool ruleRunsIn(const model::Game& game, const model::Component& rule,
                              const std::string& variantId);
// Gives the rules that have no role one: a game rule where every variant it is in is a custom
// game, an effect otherwise. Run with ensureVariant(), on every project and import.
void ensureRuleRoles(model::Game& game);

// What a variant is called in the tree when it has no title of its own: "ROM dh_lx2", or
// "Custom Game".
[[nodiscard]] std::string variantEngine(const model::Component& variant);
[[nodiscard]] std::string variantRom(const model::Component& variant);

} // namespace ppucconfig::runtime
