#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "model/Game.h"
#include "value/Value.h"

namespace ppucconfig::model {

// What the project knows about the original game, for whoever works on it: the original manual
// and the rule sheets, tips and strategy guides found for it. Reverse engineering a ROM and
// writing rules lean on them, and a rule's notes or the author's handbook cite them by tag
// ("R1", "M2"). Kept in the machine's field "sources", a list of
// {kind, tag, title, url, file, note}; a file is a document of the project
// (project/media/manuals/), never in the game folder. Nothing of it is written to the game
// folder.

inline constexpr const char* kSourcesField = "sources";
inline constexpr const char* kManualsFolder = "project/media/manuals/";

enum class SourceKind {
    // The original manual: operations, service or parts manual, schematics.
    Manual,
    // A rule sheet: what the game does.
    RuleSheet,
    // Tips and strategy: how to play it.
    Strategy,
    Other,
};

struct Source {
    SourceKind kind = SourceKind::Other;
    // A short name to cite it by: "R1", "M2".
    std::string tag;
    std::string title;
    // Where it is on the web.
    std::string url;
    // A document of the project, its path (project/media/manuals/...).
    std::string file;
    // What it covers, how far to trust it, as of when.
    std::string note;
};

[[nodiscard]] std::string_view sourceKindName(SourceKind kind);
[[nodiscard]] SourceKind sourceKindOf(std::string_view name);

[[nodiscard]] std::vector<Source> sources(const Game& game);
// The field's value; nothing for no sources.
[[nodiscard]] std::optional<value::Value> sourcesValue(const std::vector<Source>& sources);
// Whether the project has the original manual, as a file or a link.
[[nodiscard]] bool hasOriginalManual(const Game& game);

} // namespace ppucconfig::model
