#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "io/Zip.h"
#include "model/Game.h"
#include "value/Value.h"

namespace ppucconfig::project {

// Components as entries of a zip: "<prefix><folder>/<id>.json" with the change information and
// the fields, and "<prefix><folder>/<id>.<name>" for each attachment. The project file keeps them
// under "project/" (the game itself as project/game.json), its team base copies under
// "team/base/", and a change package under "project/" as well. The game's folder is "game".

[[nodiscard]] value::Value componentDocument(const model::Component& component);
[[nodiscard]] std::optional<model::Component> componentFromDocument(const value::Value& document,
                                                                    std::string* error);

// The folder of a kind's entries, with a slash.
[[nodiscard]] std::string entryFolder(model::ComponentKind kind);

void appendComponentEntries(std::vector<std::pair<std::string, std::string>>& entries,
                            const std::string& prefix, const model::Component& component);

// Every component under the prefix, with its attachments, by ID. Names in `skip` and entries
// that are not "<uuid>.<suffix>" are left out (the latter reported). False, with `error`, when
// an entry cannot be read.
bool readComponentEntries(io::ZipReader& reader, const std::string& prefix,
                          const std::vector<std::string>& skip,
                          std::map<std::string, model::Component>& components,
                          std::vector<std::string>& messages, std::string* error);

[[nodiscard]] std::string hex(uint64_t number);
[[nodiscard]] std::optional<uint64_t> fromHex(const std::string& text);

} // namespace ppucconfig::project
