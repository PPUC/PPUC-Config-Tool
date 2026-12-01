// Team projects in the core: two copies of the minimal game, Alice's and Bob's, sharing and
// merging change packages through files, as the window does through the team's remote.

#include "TestSupport.h"
#include "edit/History.h"
#include "project/ProjectFile.h"
#include "runtime/GameFolderImport.h"
#include "team/Claims.h"
#include "team/Team.h"

using namespace ppucconfig;
using model::Component;
using model::ComponentKind;
using test::expect;
using value::Value;

namespace {

struct Copy {
    std::string member;
    std::filesystem::path file;
    model::Game game;
};

void save(Copy& copy)
{
    project::SaveOptions options;
    options.toolVersion = "test";
    options.author = copy.member;
    const project::SaveResult saved = project::saveProject(copy.game, copy.file, options);
    expect(saved.ok, copy.member + " saves: " + saved.error);
}

Copy open(const std::string& member, const std::filesystem::path& file)
{
    project::OpenResult opened = project::openProject(file);
    expect(opened.game.has_value(), "opens " + file.string());
    return {member, file, std::move(*opened.game)};
}

std::string idOf(const model::Game& game, ComponentKind kind, int64_t number)
{
    for (const Component* component : game.ofKind(kind)) {
        if (model::intField(component->fields, "number") == number) {
            return component->id;
        }
    }
    test::fail("no " + std::string(model::kindName(kind)) + " " + std::to_string(number));
}

void set(model::Game& game, const std::string& id, const char* key, int64_t value)
{
    edit::History history;
    history.apply(game, edit::setField(game, id, key, Value::integer(value)));
}

int64_t field(const model::Game& game, const std::string& id, const char* key)
{
    return model::intField(game.find(id)->fields, key, -1);
}

// Shares what the copy changed: saved, packaged, written beside it, recorded, saved again.
team::ChangePackage share(Copy& copy, const std::filesystem::path& folder, int64_t time)
{
    save(copy);
    team::ChangePackage package = team::makeChangePackage(copy.game, copy.member, time, "test");
    std::string error;
    const std::filesystem::path file = folder / team::packageFileName(package);
    expect(team::writeChangePackage(file, package, "test", &error), "writes: " + error);
    std::optional<team::ChangePackage> read = team::readChangePackage(file, &error);
    expect(read.has_value(), "reads the package back: " + error);
    expect(read->components.size() == package.components.size() &&
               read->deleted == package.deleted && read->base == package.base,
           "the package survives its file");
    team::recordShared(copy.game, package);
    save(copy);
    return *read;
}

team::MergeCounts merge(Copy& copy, const team::ChangePackage& package,
                        const team::MergeChoices& choices = {})
{
    const team::MergeCounts counts = team::mergeChangePackage(copy.game, package, choices);
    save(copy);
    return counts;
}

void testShareAndMerge()
{
    test::TemporaryFolder folder;
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    Copy alice{"alice", folder.path() / "alice.ppuc", std::move(*imported.game)};
    save(alice);
    alice.game.team() = team::startTeam(alice.game, "folder:" + folder.path().string(), "alice",
                                        {"alice", "bob"}, "alice");
    save(alice);
    std::filesystem::copy_file(alice.file, folder.path() / "bob.ppuc");
    Copy bob = open("bob", folder.path() / "bob.ppuc");
    team::joinTeam(bob.game, "bob");
    expect(bob.game.team()->member == "bob" && team::changesSinceCommon(bob.game).empty(),
           "Bob starts from Alice's snapshot with nothing changed");

    const std::string knocker = idOf(alice.game, ComponentKind::Output, 7);
    const std::string coinDoor = idOf(alice.game, ComponentKind::Switch, 22);
    const std::string flipper = idOf(alice.game, ComponentKind::Output, 45);

    // Each changes something of their own: both merges take the other's.
    set(alice.game, knocker, "maxPulseTime", 25);
    set(bob.game, coinDoor, "debounce", 30);
    const team::ChangePackage fromAlice = share(alice, folder.path(), 1000);
    expect(alice.game.teamBase().count(knocker) == 1,
           "Alice's copy keeps the common version of what she changed");
    expect(open("alice", alice.file).game.teamBase().count(knocker) == 1,
           "in the project file");
    const team::ChangePackage fromBob = share(bob, folder.path(), 2000);
    expect(fromAlice.components.size() == 1 && fromBob.components.size() == 1,
           "a package carries what its author changed, nothing else");

    team::MergeCounts counts = merge(bob, fromAlice);
    expect(counts.taken == 1 && counts.conflicts == 0, "Bob takes Alice's change");
    expect(field(bob.game, knocker, "maxPulseTime") == 25, "Bob has Alice's knocker");
    counts = merge(alice, fromBob);
    expect(counts.taken == 1 && field(alice.game, coinDoor, "debounce") == 30,
           "Alice takes Bob's change");
    expect(team::planMerge(alice.game, fromBob).problem == "the package is merged already",
           "a package is merged once");
    expect(!team::planMerge(alice.game, fromAlice).problem.empty(),
           "a copy does not merge its own package");

    // Both change the flipper: a conflict, decided for the partner's version.
    set(alice.game, flipper, "maxPulseTime", 35);
    set(bob.game, flipper, "maxPulseTime", 30);
    const team::ChangePackage aliceFlipper = share(alice, folder.path(), 3000);
    // A merge judges saved revisions: the window saves before it merges, and so does Bob here.
    save(bob);
    const team::MergePlan plan = team::planMerge(bob.game, aliceFlipper);
    expect(plan.conflictCount() == 1, "both changed the flipper: one conflict");
    counts = merge(bob, aliceFlipper, {{flipper, team::MergeChoice::Theirs}});
    expect(field(bob.game, flipper, "maxPulseTime") == 35, "Bob takes Alice's flipper");
    expect(team::changesSinceCommon(bob.game).empty(),
           "with theirs taken, Bob has nothing of his own left to share");

    // Bob shares (nothing but the merges he made): Alice's packages become common.
    expect(alice.game.team()->sent.size() == 2, "Alice waits for Bob's merges of two packages");
    set(bob.game, coinDoor, "debounce", 40);
    const team::ChangePackage bobAgain = share(bob, folder.path(), 4000);
    merge(alice, bobAgain);
    expect(alice.game.team()->sent.empty(),
           "once Bob merged them, Alice's packages are common and wait no more");
    expect(field(alice.game, coinDoor, "debounce") == 40, "and Alice has Bob's newest change");

    // A deletion against a change: kept, it goes back to the other as added.
    const std::string tilt = idOf(alice.game, ComponentKind::Switch, 13);
    edit::History history;
    history.apply(alice.game, edit::removeComponent(alice.game, tilt));
    set(bob.game, tilt, "debounce", 15);
    const team::ChangePackage deletion = share(alice, folder.path(), 5000);
    expect(deletion.deleted.count(tilt) == 1, "the package carries the deletion");
    save(bob);
    expect(team::planMerge(bob.game, deletion).conflictCount() == 1,
           "Bob changed what Alice deleted: a conflict");
    merge(bob, deletion, {{tilt, team::MergeChoice::Mine}});
    expect(bob.game.find(tilt) != nullptr, "Bob keeps his switch");
    const team::ChangePackage kept = share(bob, folder.path(), 6000);
    expect(team::planMerge(alice.game, kept).items.front().action == team::MergeAction::Add,
           "and it comes back to Alice as added");
    merge(alice, kept);
    expect(alice.game.find(tilt) != nullptr && field(alice.game, tilt, "debounce") == 15,
           "Alice has it again, with Bob's change");

    expect(alice.game.team()->history.size() >= 6, "the history lists what was shared and merged");
    expect(team::hasUnsavedChanges(alice.game) == false, "everything is saved");
}

void testClaims()
{
    team::ChangeSet changes;
    changes.changed["a"] = "r1";
    changes.deleted["b"] = "r0";
    team::Claims claims;
    claims.claims.push_back({"x", "bob", 5, false, "rx"});
    team::Claims mine = team::withMyClaims(claims, "alice", changes, {"c"}, {"d"}, 100);
    expect(mine.claims.size() == 5, "Bob's claim stays, Alice's four are added");
    team::Claims later = team::withMyClaims(mine, "alice", changes, {}, {}, 200);
    for (const team::Claim& claim : later.claims) {
        if (claim.id == "a") {
            expect(claim.sinceMs == 100 && claim.revision == "r1",
                   "a claim keeps its time and names the saved revision");
        }
        expect(claim.id != "c" && claim.id != "d", "claims that ended are gone");
    }

    std::string error;
    const std::optional<team::Claims> parsed = team::parseClaims(team::writeClaims(mine), &error);
    expect(parsed && *parsed == mine, "claims survive claims.json");
    expect(team::parseClaims("", &error).has_value(), "an empty file is no claims");

    expect(team::blockingClaim(mine, "x", "alice", "") != nullptr,
           "Bob's claim keeps Alice from his component");
    expect(team::blockingClaim(mine, "x", "alice", "rx") == nullptr,
           "until she merged his version");
    expect(team::blockingClaim(mine, "a", "alice", "") == nullptr, "her own claims never block");
}

} // namespace

void runTeamTests()
{
    testShareAndMerge();
    testClaims();
}
