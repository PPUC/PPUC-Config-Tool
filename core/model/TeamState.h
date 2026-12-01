#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "value/Value.h"

namespace ppucconfig::model {

// What a copy of a team project keeps about the team (core/team/Team.h), after ColorizingDMD's
// TeamState: the team works on copies of one project, each member's changes go to the others as
// change packages, and every copy knows the common state, what all members had at the last point
// all of them did. Saved in the project file as team/state.json; a project without it is a solo
// one.

// A change package this copy shared, and the members that merged it. Once every member has, its
// components are common.
struct SentPackage {
    std::string id;
    int64_t createdMs = 0;
    // The revision of each component it carried; empty: it deleted the component.
    std::map<std::string, std::string> components;
    std::vector<std::string> mergedBy;

    bool operator==(const SentPackage&) const = default;
};

// A package as the team history shows it: who shared it, when, the comment, and what it did.
struct TeamHistoryEntry {
    std::string packageId;
    std::string author;
    int64_t createdMs = 0;
    std::string comment;
    std::vector<std::string> added;
    std::vector<std::string> changed;
    std::vector<std::string> deleted;

    bool operator==(const TeamHistoryEntry&) const = default;
};

struct TeamState {
    // Where the claims and packages are: "github:<owner>/<name>" or "folder:<path>".
    std::string remote;
    std::string owner;
    // Every member's name: GitHub logins, or the names members gave themselves on a folder.
    std::vector<std::string> members;
    // The member this copy is.
    std::string member;
    // The snapshot every member started from; a new snapshot starts the team anew.
    std::string snapshotId;
    // Every component's revision at the last point all members had it.
    std::map<std::string, std::string> common;
    std::vector<SentPackage> sent;
    // The partners' packages merged into this copy.
    std::vector<std::string> mergedPackages;
    // The packages this copy shared and merged, in that order.
    std::vector<TeamHistoryEntry> history;

    bool operator==(const TeamState&) const = default;
};

// team/state.json of the project file.
[[nodiscard]] value::Value teamStateToValue(const TeamState& team);
[[nodiscard]] TeamState teamStateFromValue(const value::Value& document);

} // namespace ppucconfig::model
