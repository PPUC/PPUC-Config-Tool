#pragma once

#include <string>
#include <vector>

#include "model/Game.h"

namespace ppucconfig::runtime {

// A project's two kinds of handbook, both Markdown files of the project:
// - the author's, for whoever works on the game (how it is made, the names, where each rule
//   comes from): a .md under project/media/manuals/ (model::kManualsFolder), never exported;
// - a variant's player handbook, how its game plays: HANDBOOK.md among the variant's own files
//   (variantFilesPrefix()), which goes into the variant's game folder.

inline constexpr const char* kPlayerHandbookFile = "HANDBOOK.md";

// The path of the variant's player handbook; empty when the project has none.
[[nodiscard]] std::string playerHandbook(const model::Game& game, const std::string& variantId);
// The author's handbooks: the Markdown files of the project's manuals, in the project's order.
[[nodiscard]] std::vector<std::string> authorHandbooks(const model::Game& game);

} // namespace ppucconfig::runtime
