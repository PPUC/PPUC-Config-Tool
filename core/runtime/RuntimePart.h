#pragma once

#include <functional>
#include <string>
#include <vector>

#include "model/Game.h"
#include "text/Message.h"
#include "value/Value.h"

namespace ppucconfig::runtime {

// The game folder ppuc-pinmame runs, generated from the project part (docs/DESIGN.md, "The
// project file"): what every save writes beside project/ and what an export for distribution
// consists of. Assets (model::Asset) are not generated; they are copied as they are.

// Names in the game folder.
inline constexpr const char* kIoBoardsFile = "io-boards.yaml";
inline constexpr const char* kGameFile = "game.yaml";
inline constexpr const char* kIniFile = "ppuc.ini";
inline constexpr const char* kRulesFolder = "rules";

// The keys of the game component (model::Game::game()).
inline constexpr const char* kGameTitle = "title";
// io-boards.yaml's top level, except for the sections made of components. Those keep their
// place as null members (componentSections()); one that is not there is written after the others
// when it has entries.
inline constexpr const char* kGameIoBoards = "ioBoards";
// game.yaml's blocks (tilt, ballSave, emGame, kit, and any other), with the switches and coils
// they name as references (gameBlockReferences()).
inline constexpr const char* kGameGameYaml = "gameYaml";
// ppuc.ini, by section.
inline constexpr const char* kGameIni = "ini";
// The titles and credits of the music: a list of {file, title, attribution}, file relative to
// music/. Written as music/tracks.yaml, which ppuc's song chooser reads.
inline constexpr const char* kGameMusic = "music";
inline constexpr const char* kMusicFolder = "music";
inline constexpr const char* kMusicTracksFile = "music/tracks.yaml";
// The slides of attract mode: their order and words, the pictures beside it.
inline constexpr const char* kSlidesFolder = "slides";
inline constexpr const char* kSlidesFile = "slides/slides.yaml";
// The playfield: its picture (a file of the game folder, the machine's or a variant's own) and,
// when there is one, where the devices are on it, for ppuc's switch, lamp, coil and flasher
// tests (playfieldDocument()).
inline constexpr const char* kPlayfieldPicture = "playfield/playfield.png";
inline constexpr const char* kPlayfieldFile = "playfield/playfield.yaml";

// The blocks that belong in game.yaml, not in io-boards.yaml; ppuc refuses one in both.
[[nodiscard]] bool isGameBlock(const std::string& key);

// The sections of io-boards.yaml made of components, in the order config-tool writes them.
[[nodiscard]] const std::vector<std::string>& componentSections();

// Where game.yaml names a switch or a coil, as ppuc's src/game/GameConfigYaml.cpp reads it, and
// where io-boards.yaml's own settings do (the switch groups). Stored as the ID of the switch or
// output, so that renumbering one follows; a number nothing in the project has stays a number.
// Lamps stay numbers: one lamp number may light several LEDs. A "*" in the path is every
// member of a map there (emGame.names.coils.<name>, switchGroups.<group>).
struct GameBlockReference {
    std::vector<std::string> path;
    model::ComponentKind target;
    bool list = false;
    // The game's field the path starts in: kGameGameYaml or kGameIoBoards.
    const char* root = kGameGameYaml;
};
[[nodiscard]] const std::vector<GameBlockReference>& gameBlockReferences();

// Calls `visit` with the map holding each field the reference names in `root`, its key, and the
// field's path with the members "*" stands for ("switchGroups.lanes.switches").
void forEachReference(value::Value& root, const GameBlockReference& reference,
                      const std::function<void(value::Value& parent, const std::string& key,
                                               const std::string& where)>& visit);
// Numbers at the references' places as the IDs of what they name, where exactly one switch or
// output of the game has the number. For importers: the files have numbers.
void linkReferences(model::Game& game);

// A new game: the sections of io-boards.yaml in config-tool's order, all written even when empty.
[[nodiscard]] model::Game newGame(const std::string& title);

struct GeneratedFile {
    std::string path;
    std::string bytes;
};

struct RuntimePart {
    std::vector<GeneratedFile> files;
    // What could not be generated as the project says: a reference to a component that is
    // gone, a device on a board that is not there. The files are written regardless.
    std::vector<std::string> issues;
    // The same as messages, for the window to translate.
    std::vector<text::Message> issueTexts;
};

// io-boards.yaml as a document, for the generator and for comparing.
[[nodiscard]] value::Value ioBoardsDocument(const model::Game& game,
                                            std::vector<std::string>* issues = nullptr);

// What ppuc.ini's switches for the packs and the rules follow from what the game holds, when the
// project does not set them: [Runtime] AltSound with an AltSound pack (pinmame/altsound/), PUP
// with a PUP pack (pup/pupvideos/), AltColor with a colorization (pinmame/altcolor/), B2S with a
// backglass (*.directb2s), Rules with an enabled rule. Only ever "true": a key the game has no
// content for is left to ppuc's default, and one the project sets, "false" included, wins.
enum class DerivedReason {
    AltSoundPack,
    PupPack,
    Colorization,
    Backglass,
    Rules,
};
struct DerivedIniKey {
    std::string section;
    std::string key;
    std::string value;
    DerivedReason reason = DerivedReason::Rules;
};
// For one game as it runs (a resolved variant), whether the project sets the keys or not.
[[nodiscard]] std::vector<DerivedIniKey> derivedIniKeys(const model::Game& game);

// For a project with variants (runtime/Variants.h): its default variant's game folder; another
// variant's is generateRuntimePart(resolveVariant(game, id)).
[[nodiscard]] RuntimePart generateRuntimePart(const model::Game& game);

// The file name of a rule in rules/: the one it was imported with, or "<weight>-<title>.lua" as
// config-tool names them (weight four digits, title in lower case with dashes).
[[nodiscard]] std::string ruleFileName(const model::Component& rule);

// The slides ppuc shows, in slides.yaml's form: the enabled slides in their order (weight, then
// title), each with a picture or words, then the music's credits, two tracks to a slide, as
// config-tool's musicAttributionSlides() made them. Empty when there are none.
[[nodiscard]] value::Value slidesDocument(const model::Game& game);
// Where the devices are on the playfield picture, as playfield/playfield.yaml has it: the
// picture's name beside it and, under switches, lamps, flashers and coils, a list of
// {number, x, y, description} for every active device with a position (x across, y from the
// flipper end up, 0 to 1). Null when the game folder has no playfield picture or no device a
// position.
[[nodiscard]] value::Value playfieldDocument(const model::Game& game);
// The credit slides alone.
[[nodiscard]] std::vector<value::Value> musicCreditSlides(const model::Game& game);

} // namespace ppucconfig::runtime
