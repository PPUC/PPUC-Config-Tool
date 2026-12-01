#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "model/Game.h"
#include "model/TeamState.h"

namespace ppucconfig::team {

// Team projects, after ColorizingDMD's (docs/DESIGN.md, "Teams"): several authors work on copies
// of one project. What a member changed since the common state goes to the others as a change
// package, and they merge it: what only the partner changed is taken, what both changed is a
// conflict the author decides. Revisions are given by saves only, so a copy is saved before it
// shares or merges, and after it merged.
//
// Components are compared by revision, a game's whole settings (the game component) included.
// Assets (ROMs, translites, packs) are not part of a change package: they have no revision, and
// they are large; a team hands the project file on again when they change.

// Whether the game differs from what it was saved as: an edit, an added or a deleted component.
[[nodiscard]] bool hasUnsavedChanges(const model::Game& game);

// Makes the game a team project: the snapshot every member starts from is the game as it is
// saved now. Throws std::logic_error when it has unsaved changes.
[[nodiscard]] model::TeamState startTeam(const model::Game& game, std::string remote,
                                         std::string owner, std::vector<std::string> members,
                                         std::string member);

// The copy as another member of the team: a partner opens the project file the owner handed on
// and works in it as themself. Throws std::invalid_argument for a member the team does not have.
void joinTeam(model::Game& game, const std::string& member);

// What this copy changed since the common state.
struct ChangeSet {
    // Changed or added components and their revision now.
    std::map<std::string, std::string> changed;
    // Components deleted since, with their common revision.
    std::map<std::string, std::string> deleted;

    [[nodiscard]] bool empty() const { return changed.empty() && deleted.empty(); }
};

[[nodiscard]] ChangeSet changesSinceCommon(const model::Game& game);

// A member's change package: the components changed since the common state, as they are now.
struct ChangePackage {
    std::string packageId;
    std::string author;
    int64_t createdMs = 0;
    std::string snapshotId;
    // The author's description for the partners; may be empty.
    std::string comment;
    // Each carried component's common revision when the author shared it; empty: added since.
    std::map<std::string, std::string> base;
    // Components the author deleted, with their common revision.
    std::map<std::string, std::string> deleted;
    // The partners' packages the author had merged.
    std::vector<std::string> merged;
    std::vector<model::Component> components;

    [[nodiscard]] const model::Component* component(const std::string& id) const;
};

// The package of what changed since the common state. Throws std::logic_error for a solo
// project or one with unsaved changes.
[[nodiscard]] ChangePackage makeChangePackage(const model::Game& game, const std::string& author,
                                              int64_t createdMs, const std::string& comment);
// "<created ms>-<author>-<package id>.ppucchanges", the name a package goes by on the remote, so
// that a listing sorted by name is in the order the packages were shared.
[[nodiscard]] std::string packageFileName(const ChangePackage& package);
inline constexpr const char* kChangePackageExtension = ".ppucchanges";

// A change package is a zip like the project file: project/manifest.json (format "PPUC config
// tool changes") and the components under project/.
bool writeChangePackage(const std::filesystem::path& path, const ChangePackage& package,
                        const std::string& toolVersion, std::string* error);
[[nodiscard]] std::optional<ChangePackage> readChangePackage(const std::filesystem::path& path,
                                                             std::string* error);

// Records a package this copy shared: it waits for the partners' merges (TeamState::sent) and is
// in the history.
void recordShared(model::Game& game, const ChangePackage& package);

// What a merge does with one component.
enum class MergeAction {
    // Only the partner changed it: theirs is taken.
    Take,
    // Both have the same revision already.
    Same,
    // The partner added it.
    Add,
    // Only the partner deleted it: it is deleted.
    Delete,
    // The partner deleted it, and this copy does not have it either.
    AlreadyDeleted,
    // Both changed it: the author keeps one (MergeChoice).
    Conflict,
    // The partner deleted it, this copy changed it.
    DeleteConflict,
    // The partner changed it, this copy deleted it.
    RestoreConflict,
};

struct MergeItem {
    std::string id;
    model::ComponentKind kind = model::ComponentKind::Board;
    MergeAction action = MergeAction::Take;
};

struct MergePlan {
    // Why the package cannot be merged (another snapshot, merged already, this copy's own);
    // empty when it can.
    std::string problem;
    std::vector<MergeItem> items;

    [[nodiscard]] std::size_t conflictCount() const;
};

[[nodiscard]] MergePlan planMerge(const model::Game& game, const ChangePackage& package);

// Which side a conflict keeps: this copy's version, or the partner's (for a deletion: the
// deletion). A conflict without a choice keeps mine.
enum class MergeChoice { Mine, Theirs };
using MergeChoices = std::map<std::string, MergeChoice>;

struct MergeCounts {
    std::size_t taken = 0;
    std::size_t added = 0;
    std::size_t deleted = 0;
    std::size_t conflicts = 0;
};

// Merges the package into the game as the plan says, with the author's choices, and moves the
// common state on: what both have now is common, the package counts as merged, and this copy's
// own packages that every member has merged become common. Throws std::invalid_argument with the
// plan's problem, the game left as it was. The game is to be saved afterwards.
MergeCounts mergeChangePackage(model::Game& game, const ChangePackage& package,
                               const MergeChoices& choices);

} // namespace ppucconfig::team
