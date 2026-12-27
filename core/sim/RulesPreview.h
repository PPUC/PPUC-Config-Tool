#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "model/Game.h"

struct lua_State;

namespace ppucconfig::sim {

// A variant's Lua rules, run without a machine: in ppuc's offline simulator (libs/ppuc-lua), with
// PPUC's game kit where the game uses it. The view of the rules on the playfield
// (app/RulesPlayfieldWindow.h) reads from it which modes and shots the rules define, and which
// lamps they light while a mode runs. No boards, no ROM and no ball: time is virtual, and a run is
// the same each time it starts.

struct RulesFile {
    // As ppuc names it in its messages: "0600-mode-river.lua".
    std::string name;
    std::string text;
    // The project's rule it is; empty for the kit and its add-ons.
    std::string ruleId;
    // The kit or an add-on: what it defines is not listed.
    bool kit = false;
};

// The files ppuc loads for a variant, in its order: the kit when game.yaml has kit: true, the
// add-ons it names, the rules. `resolved` is the variant as it runs (runtime::resolveVariant()).
[[nodiscard]] std::vector<RulesFile> rulesFiles(const model::Game& resolved,
                                                const std::filesystem::path& kitFolder);

// Where a rule defines something.
struct RulesPlace {
    std::string ruleId;
    std::string file;
    int line = 0;
};

struct RulesMode {
    std::string name;
    // Its title for players (its tutorial's, else the scoreboard's); empty when it has none.
    std::string title;
    std::string text;
    std::string group;
    int64_t priority = 0;
    // "RRGGBB": one, or one per GI string, or none.
    std::vector<std::string> colors;
    // The shots it has a handler for, and the switches it listens to by number.
    std::vector<std::string> shots;
    std::vector<int> switches;
    // Its plain settings (config), by name.
    std::vector<std::pair<std::string, std::string>> config;
    // Runs the whole game: progress, bonus, a feature that is always there.
    bool persistent = false;
    bool mustComplete = false;
    RulesPlace place;
};

struct RulesShot {
    std::string name;
    std::string group;
    std::vector<int> switches;
    // The switches one of which has to close before (a ramp's entrance).
    std::vector<int> after;
    // Its inserts.
    std::vector<int> lamps;
    RulesPlace place;
};

struct RulesLamp {
    int number = 0;
    // "RRGGBB" while the rules give it a color of its own.
    std::string color;
    // Blinking, with these times in milliseconds; steady when `onMs` is 0.
    int onMs = 0;
    int offMs = 0;
    // The mode looked at lights it.
    bool own = false;
};

struct RulesSnapshot {
    // Virtual milliseconds since the start.
    int64_t now = 0;
    int64_t score = 0;
    bool inGame = false;
    std::vector<std::string> running;
    std::vector<RulesLamp> lamps;
};

class RulesPreview {
public:
    // `balls`: the machine's. `language`: which text of several the modes' titles are in.
    RulesPreview(std::vector<RulesFile> files, const model::Game& resolved,
                 const std::string& language = "en");
    ~RulesPreview();
    RulesPreview(const RulesPreview&) = delete;
    RulesPreview& operator=(const RulesPreview&) = delete;

    // Whether the kit is there: without it there are no modes and shots to list, only lamps.
    [[nodiscard]] bool usesKit() const { return m_usesKit; }
    // In the order the rules define them.
    [[nodiscard]] const std::vector<RulesMode>& modes() const { return m_modes; }
    [[nodiscard]] const std::vector<RulesShot>& shots() const { return m_shots; }
    [[nodiscard]] const RulesMode* mode(const std::string& name) const;
    [[nodiscard]] const RulesShot* shot(const std::string& name) const;

    void startAttract();
    // A one-player game on ball 1, the ball in play.
    void startGame();
    // Starts a mode as the rules do (kit.modes.start); false when it does not run afterwards: it
    // refused, or it waits for something the game has not reached.
    bool startMode(const std::string& name);
    [[nodiscard]] bool running(const std::string& name);
    void advance(int64_t milliseconds);
    // What is lit now; `mode`: whose lamps are marked as its own.
    [[nodiscard]] RulesSnapshot snapshot(const std::string& mode = {});
    // What Lua said against the rules so far, each once: "0600-mode-river.lua:12: ...".
    [[nodiscard]] const std::vector<std::string>& problems() const { return m_problems; }
    // The place a message names at its start; without a rule ID when it names no rule.
    [[nodiscard]] RulesPlace placeOf(const std::string& message) const;

private:
    struct Host;
    // Calls a function of the Lua side with the arguments pushed by `push`; its result is left
    // on the stack. False, with a problem noted, when it failed.
    bool call(const char* function, const std::string* text = nullptr,
              const int64_t* number = nullptr);
    void note(const std::string& problem);

    std::unique_ptr<Host> m_host;
    std::vector<RulesFile> m_files;
    bool m_usesKit = false;
    std::vector<RulesMode> m_modes;
    std::vector<RulesShot> m_shots;
    std::vector<std::string> m_problems;
};

} // namespace ppucconfig::sim
