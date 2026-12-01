#include "team/Team.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>

#include "io/Json.h"
#include "io/Zip.h"
#include "project/ComponentEntries.h"

namespace ppucconfig::team {

using model::Component;
using model::ComponentKind;
using model::Game;
using model::TeamState;
using value::Value;

namespace {

constexpr const char* kPackageFormatName = "PPUC config tool changes";
constexpr int64_t kPackageFormatVersion = 1;
constexpr const char* kManifest = "project/manifest.json";
constexpr const char* kComponents = "project/";

// The revision of every component of the game, the game itself included.
std::map<std::string, std::string> revisionsOf(const Game& game)
{
    std::map<std::string, std::string> revisions;
    revisions[game.game().id] = game.game().change.revision;
    for (const Component& component : game.components()) {
        revisions[component.id] = component.change.revision;
    }
    return revisions;
}

const TeamState& teamOf(const Game& game)
{
    if (!game.team()) {
        throw std::logic_error("the project is no team project");
    }
    return *game.team();
}

Value revisionMap(const std::map<std::string, std::string>& map)
{
    Value result = Value::map();
    for (const auto& [id, revision] : map) {
        result.set(id, Value::string(revision));
    }
    return result;
}

std::map<std::string, std::string> revisionMapOf(const Value* map)
{
    std::map<std::string, std::string> result;
    if (map && map->isMap()) {
        for (const Value::Member& member : map->members()) {
            result[member.first] = member.second.text();
        }
    }
    return result;
}

// Where a component of the kind goes when it is added: after the last of its kind.
std::size_t insertionIndex(const Game& game, ComponentKind kind)
{
    for (std::size_t i = game.components().size(); i > 0; --i) {
        if (game.components()[i - 1].kind == kind) {
            return i;
        }
    }
    return game.components().size();
}

// This copy's packages the partner had merged, as the package says: once every member has, they
// are common. Done before a merge is planned, so that what the partner now has of this copy's
// counts (a deletion of mine the partner merged is no longer common, say).
void applyPartnerMerges(TeamState& team, const ChangePackage& package)
{
    for (auto sent = team.sent.begin(); sent != team.sent.end();) {
        if (std::find(package.merged.begin(), package.merged.end(), sent->id) !=
                package.merged.end() &&
            std::find(sent->mergedBy.begin(), sent->mergedBy.end(), package.author) ==
                sent->mergedBy.end()) {
            sent->mergedBy.push_back(package.author);
        }
        const bool everyone =
            std::all_of(team.members.begin(), team.members.end(), [&](const std::string& member) {
                return member == team.member ||
                       std::find(sent->mergedBy.begin(), sent->mergedBy.end(), member) !=
                           sent->mergedBy.end();
            });
        if (!everyone) {
            ++sent;
            continue;
        }
        // Every member has this revision now, whatever this copy did with it since.
        for (const auto& [id, revision] : sent->components) {
            if (revision.empty()) {
                team.common.erase(id);
            } else {
                team.common[id] = revision;
            }
        }
        sent = team.sent.erase(sent);
    }
}

} // namespace

bool hasUnsavedChanges(const Game& game)
{
    auto changed = [](const Component& component) {
        return component.change.revision.empty() ||
               model::contentHash(component) != component.change.hash;
    };
    if (changed(game.game())) {
        return true;
    }
    std::set<std::string> ids;
    for (const Component& component : game.components()) {
        if (changed(component)) {
            return true;
        }
        ids.insert(component.id);
    }
    for (const auto& [id, component] : game.saved()) {
        if (id != game.game().id && !ids.count(id)) {
            return true;
        }
    }
    return false;
}

TeamState startTeam(const Game& game, std::string remote, std::string owner,
                    std::vector<std::string> members, std::string member)
{
    if (hasUnsavedChanges(game)) {
        throw std::logic_error("save the project first");
    }
    TeamState team;
    team.remote = std::move(remote);
    team.owner = std::move(owner);
    team.members = std::move(members);
    team.member = std::move(member);
    if (std::find(team.members.begin(), team.members.end(), team.member) == team.members.end()) {
        team.members.push_back(team.member);
    }
    team.snapshotId = model::newUuid();
    team.common = revisionsOf(game);
    return team;
}

void joinTeam(Game& game, const std::string& member)
{
    TeamState& team = const_cast<TeamState&>(teamOf(game));
    if (std::find(team.members.begin(), team.members.end(), member) == team.members.end()) {
        throw std::invalid_argument(member + " is not a member of the team");
    }
    team.member = member;
}

ChangeSet changesSinceCommon(const Game& game)
{
    const TeamState& team = teamOf(game);
    ChangeSet changes;
    const std::map<std::string, std::string> now = revisionsOf(game);
    for (const auto& [id, revision] : now) {
        const auto common = team.common.find(id);
        if (common == team.common.end() || common->second != revision) {
            changes.changed[id] = revision;
        }
    }
    for (const auto& [id, revision] : team.common) {
        if (!now.count(id)) {
            changes.deleted[id] = revision;
        }
    }
    return changes;
}

const Component* ChangePackage::component(const std::string& id) const
{
    for (const Component& item : components) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

ChangePackage makeChangePackage(const Game& game, const std::string& author, int64_t createdMs,
                                const std::string& comment)
{
    const TeamState& team = teamOf(game);
    if (hasUnsavedChanges(game)) {
        throw std::logic_error("save the project first");
    }
    const ChangeSet changes = changesSinceCommon(game);
    ChangePackage package;
    package.packageId = model::newUuid();
    package.author = author;
    package.createdMs = createdMs;
    package.snapshotId = team.snapshotId;
    package.comment = comment;
    package.deleted = changes.deleted;
    package.merged = team.mergedPackages;
    for (const auto& [id, revision] : changes.changed) {
        const auto common = team.common.find(id);
        package.base[id] = common == team.common.end() ? std::string() : common->second;
        package.components.push_back(*game.find(id));
    }
    return package;
}

std::string packageFileName(const ChangePackage& package)
{
    std::string author;
    for (const char c : package.author) {
        author += std::isalnum(static_cast<unsigned char>(c)) || c == '-' ? c : '_';
    }
    return std::to_string(package.createdMs) + "-" + author + "-" + package.packageId +
           kChangePackageExtension;
}

bool writeChangePackage(const std::filesystem::path& path, const ChangePackage& package,
                        const std::string& toolVersion, std::string* error)
{
    Value manifest = Value::map();
    manifest.set("format", Value::string(kPackageFormatName));
    manifest.set("formatVersion", Value::integer(kPackageFormatVersion));
    manifest.set("toolVersion", Value::string(toolVersion));
    manifest.set("packageId", Value::string(package.packageId));
    manifest.set("author", Value::string(package.author));
    manifest.set("created", Value::integer(package.createdMs));
    manifest.set("snapshotId", Value::string(package.snapshotId));
    manifest.set("comment", Value::string(package.comment));
    manifest.set("base", revisionMap(package.base));
    manifest.set("deleted", revisionMap(package.deleted));
    Value merged = Value::list();
    for (const std::string& id : package.merged) {
        merged.push(Value::string(id));
    }
    manifest.set("merged", std::move(merged));

    std::vector<std::pair<std::string, std::string>> entries = {
        {kManifest, io::writeJson(manifest)}};
    for (const Component& component : package.components) {
        project::appendComponentEntries(entries, kComponents, component);
    }
    io::ZipWriter writer(path);
    for (const auto& [name, bytes] : entries) {
        if (!writer.add(name, bytes)) {
            *error = writer.error();
            return false;
        }
    }
    if (!writer.finish()) {
        *error = writer.error();
        return false;
    }
    return true;
}

std::optional<ChangePackage> readChangePackage(const std::filesystem::path& path,
                                               std::string* error)
{
    io::ZipReader reader(path);
    if (!reader.isOpen()) {
        *error = reader.error();
        return std::nullopt;
    }
    const std::optional<std::string> text = reader.read(kManifest);
    io::YamlParseResult manifest = text ? io::parseJson(*text) : io::YamlParseResult{{}, "none"};
    if (!manifest.error.empty() || model::textField(manifest.document, "format") !=
                                       kPackageFormatName) {
        *error = path.string() + " is no change package of the config tool";
        return std::nullopt;
    }
    if (model::intField(manifest.document, "formatVersion", -1) > kPackageFormatVersion) {
        *error = path.string() + " was made by a newer config tool; update this one";
        return std::nullopt;
    }
    ChangePackage package;
    const Value& document = manifest.document;
    package.packageId = model::textField(document, "packageId");
    package.author = model::textField(document, "author");
    package.createdMs = model::intField(document, "created");
    package.snapshotId = model::textField(document, "snapshotId");
    package.comment = model::textField(document, "comment");
    package.base = revisionMapOf(document.find("base"));
    package.deleted = revisionMapOf(document.find("deleted"));
    if (const Value* merged = document.find("merged"); merged && merged->isList()) {
        for (const Value& id : merged->items()) {
            package.merged.push_back(id.text());
        }
    }
    std::map<std::string, Component> components;
    std::vector<std::string> messages;
    if (!project::readComponentEntries(reader, kComponents, {kManifest}, components, messages,
                                       error)) {
        return std::nullopt;
    }
    for (auto& [id, component] : components) {
        if (!package.base.count(id)) {
            *error = path.string() + " carries a component it does not list";
            return std::nullopt;
        }
        package.components.push_back(std::move(component));
    }
    return package;
}

void recordShared(Game& game, const ChangePackage& package)
{
    TeamState& team = *game.team();
    model::SentPackage sent;
    sent.id = package.packageId;
    sent.createdMs = package.createdMs;
    for (const Component& component : package.components) {
        sent.components[component.id] = component.change.revision;
    }
    for (const auto& [id, revision] : package.deleted) {
        sent.components[id] = std::string();
    }
    team.sent.push_back(std::move(sent));

    model::TeamHistoryEntry entry;
    entry.packageId = package.packageId;
    entry.author = package.author;
    entry.createdMs = package.createdMs;
    entry.comment = package.comment;
    for (const Component& component : package.components) {
        (package.base.at(component.id).empty() ? entry.added : entry.changed)
            .push_back(component.id);
    }
    for (const auto& [id, revision] : package.deleted) {
        entry.deleted.push_back(id);
    }
    team.history.push_back(std::move(entry));
}

std::size_t MergePlan::conflictCount() const
{
    return static_cast<std::size_t>(std::count_if(items.begin(), items.end(), [](const MergeItem& item) {
        return item.action == MergeAction::Conflict || item.action == MergeAction::DeleteConflict ||
               item.action == MergeAction::RestoreConflict;
    }));
}

MergePlan planMerge(const Game& game, const ChangePackage& package)
{
    MergePlan plan;
    if (!game.team()) {
        plan.problem = "the project is no team project";
        return plan;
    }
    TeamState team = *game.team();
    applyPartnerMerges(team, package);
    if (package.snapshotId != team.snapshotId) {
        plan.problem = "the package belongs to another snapshot of the project";
        return plan;
    }
    if (std::find(team.mergedPackages.begin(), team.mergedPackages.end(), package.packageId) !=
        team.mergedPackages.end()) {
        plan.problem = "the package is merged already";
        return plan;
    }
    if (package.author == team.member ||
        std::any_of(team.sent.begin(), team.sent.end(),
                    [&](const model::SentPackage& sent) { return sent.id == package.packageId; })) {
        plan.problem = "the package is this copy's own";
        return plan;
    }
    for (const Component& theirs : package.components) {
        MergeItem item{theirs.id, theirs.kind, MergeAction::Take};
        const Component* mine = game.find(theirs.id);
        const auto common = team.common.find(theirs.id);
        const std::string& base = package.base.at(theirs.id);
        if (mine) {
            const bool mineChanged =
                common == team.common.end() || common->second != mine->change.revision;
            if (mine->change.revision == theirs.change.revision) {
                item.action = MergeAction::Same;
            } else if (!mineChanged || (!base.empty() && mine->change.revision == base)) {
                item.action = MergeAction::Take;
            } else {
                item.action = MergeAction::Conflict;
            }
        } else {
            item.action =
                common != team.common.end() ? MergeAction::RestoreConflict : MergeAction::Add;
        }
        plan.items.push_back(item);
    }
    for (const auto& [id, base] : package.deleted) {
        MergeItem item{id, ComponentKind::Board, MergeAction::Delete};
        if (const Component* mine = game.find(id)) {
            item.kind = mine->kind;
            const auto common = team.common.find(id);
            const bool mineChanged =
                common == team.common.end() || common->second != mine->change.revision;
            item.action = !mineChanged || mine->change.revision == base
                              ? MergeAction::Delete
                              : MergeAction::DeleteConflict;
        } else {
            item.action = MergeAction::AlreadyDeleted;
        }
        plan.items.push_back(item);
    }
    return plan;
}

MergeCounts mergeChangePackage(Game& game, const ChangePackage& package,
                               const MergeChoices& choices)
{
    const MergePlan plan = planMerge(game, package);
    if (!plan.problem.empty()) {
        throw std::invalid_argument(plan.problem);
    }
    TeamState& team = *game.team();
    applyPartnerMerges(team, package);
    MergeCounts counts;
    auto chosen = [&](const std::string& id) {
        const auto it = choices.find(id);
        return it == choices.end() ? MergeChoice::Mine : it->second;
    };
    auto put = [&](const Component& theirs) {
        if (theirs.kind == ComponentKind::Game) {
            game.game() = theirs;
            return;
        }
        if (Component* mine = game.find(theirs.id)) {
            *mine = theirs;
            return;
        }
        const std::size_t index = insertionIndex(game, theirs.kind);
        game.components().insert(game.components().begin() + static_cast<std::ptrdiff_t>(index),
                                 theirs);
    };
    auto erase = [&](const std::string& id) {
        auto& components = game.components();
        components.erase(std::remove_if(components.begin(), components.end(),
                                        [&](const Component& c) { return c.id == id; }),
                         components.end());
    };

    model::TeamHistoryEntry entry;
    entry.packageId = package.packageId;
    entry.author = package.author;
    entry.createdMs = package.createdMs;
    entry.comment = package.comment;

    for (const MergeItem& item : plan.items) {
        const Component* theirs = package.component(item.id);
        switch (item.action) {
        case MergeAction::Take:
            put(*theirs);
            team.common[item.id] = theirs->change.revision;
            entry.changed.push_back(item.id);
            ++counts.taken;
            break;
        case MergeAction::Same:
            team.common[item.id] = theirs->change.revision;
            break;
        case MergeAction::Add:
            put(*theirs);
            team.common[item.id] = theirs->change.revision;
            entry.added.push_back(item.id);
            ++counts.added;
            break;
        case MergeAction::Delete:
            erase(item.id);
            team.common.erase(item.id);
            entry.deleted.push_back(item.id);
            ++counts.deleted;
            break;
        case MergeAction::AlreadyDeleted:
            team.common.erase(item.id);
            break;
        case MergeAction::Conflict:
            ++counts.conflicts;
            if (chosen(item.id) == MergeChoice::Theirs) {
                put(*theirs);
                entry.changed.push_back(item.id);
            }
            // Theirs is what both know now; mine, when kept, goes to them with the next share.
            team.common[item.id] = theirs->change.revision;
            break;
        case MergeAction::RestoreConflict:
            ++counts.conflicts;
            if (chosen(item.id) == MergeChoice::Theirs) {
                put(*theirs);
                entry.added.push_back(item.id);
            }
            team.common[item.id] = theirs->change.revision;
            break;
        case MergeAction::DeleteConflict:
            ++counts.conflicts;
            if (chosen(item.id) == MergeChoice::Theirs) {
                erase(item.id);
                entry.deleted.push_back(item.id);
            }
            // Kept, it is no longer common: the next share brings it back to them as added.
            team.common.erase(item.id);
            break;
        }
    }
    team.mergedPackages.push_back(package.packageId);
    team.history.push_back(std::move(entry));

    return counts;
}

} // namespace ppucconfig::team
