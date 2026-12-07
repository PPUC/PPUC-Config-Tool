#pragma once

#include <string>
#include <vector>

#include "model/Game.h"

namespace ppucconfig::runtime {

// A custom game's scoreboard (ppuc's HANDBOOK, "The scoreboard"): scoreboard/scoreboard.yaml
// among the variant's files, with its pictures and font beside it. What the layout shows and
// needs, read from it and from the variant's rules, for the variant's Scoreboard page and the
// checks.

inline constexpr const char* kScoreboardFolder = "scoreboard/";
inline constexpr const char* kScoreboardFile = "scoreboard/scoreboard.yaml";

struct ScoreboardValue {
    // A value the rules set with ppuc.scoreboardSet / kit.scoreboard.set: {value.NAME}, or a
    // field's "unless: NAME".
    std::string name;
    // Fields that show it, and fields it hides while it is not empty.
    int shown = 0;
    int hides = 0;
    // Where it is set: the titles of the variant's rules that name it as a literal; "kit" when
    // ppuc's game kit sets it (mode, clock, tips, lines, language).
    std::vector<std::string> setBy;
    bool byKit = false;
};

struct ScoreboardFacts {
    // The variant has scoreboard/scoreboard.yaml.
    bool present = false;
    // It cannot be read: the YAML's error.
    std::string error;
    int width = 0;
    int height = 0;
    int fields = 0;
    std::vector<ScoreboardValue> values;
    // {player.NAME} and an icons field's source player.NAME; the same for ball.
    std::vector<std::string> playerVariables;
    std::vector<std::string> ballVariables;
    // The files it names (frame, idle, font, the icons' on and off), relative to scoreboard/,
    // and those of them the variant does not have.
    std::vector<std::string> files;
    std::vector<std::string> missing;
    // The languages it has translations for ("de"), and the callout spots.
    std::vector<std::string> languages;
    std::vector<std::string> spots;
};

[[nodiscard]] ScoreboardFacts scoreboardFacts(const model::Game& game,
                                              const std::string& variantId);

// Whether ppuc's game kit sets the value itself.
[[nodiscard]] bool kitSetsScoreboardValue(const std::string& name);

} // namespace ppucconfig::runtime
