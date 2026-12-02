#pragma once

#include <string>
#include <vector>

#include "edit/History.h"
#include "model/Game.h"
#include "text/Message.h"

namespace ppucconfig::edit {

// Another game of the same machine, added to a project as a variant (docs/VARIANTS.md, step 5):
// a config-tool download, a game folder or a project file of, say, a custom game for a machine
// whose project holds the original ROM.
struct VariantImport {
    // The variants of the import (with their DIP switches and rules) and the files of its game
    // folder the project does not have, as one step.
    Command command;
    // The first new variant.
    std::string variantId;
    // Where the import's machine is not the project's: boards and devices only one of them
    // has, and fields that differ. The project's machine stays as it is.
    std::vector<text::Message> differences;
    // What was not taken over: the import's slides, files the project has otherwise.
    std::vector<text::Message> notes;
};

// The import's enabled variants as new variants of the project. References to switches and
// coils (game.yaml, the switch groups) follow the devices with the same number in the project,
// or become the number where the project has none.
[[nodiscard]] VariantImport importAsVariant(const model::Game& project,
                                            const model::Game& imported);

// The differences of the two machines' wiring, as importAsVariant() reports them.
[[nodiscard]] std::vector<text::Message> compareMachines(const model::Game& project,
                                                         const model::Game& imported);

} // namespace ppucconfig::edit
