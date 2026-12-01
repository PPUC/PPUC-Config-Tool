#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "model/Game.h"
#include "team/Team.h"

namespace ppucconfig::team {

// The claims of a team (claims.json on the remote): which member works on which component, after
// ColorizingDMD's. The first change of a component claims it, a reservation claims it before;
// the merge that brings the change to the others makes it common, which ends the claim. The
// others see a claimed component read-only until they have merged the version the claim names.
struct Claim {
    std::string id;
    std::string login;
    int64_t sinceMs = 0;
    // Claimed before any change ("Reserve").
    bool reserved = false;
    // The claimer's saved revision of it; empty for a reservation, an edit not saved yet and a
    // deletion.
    std::string revision;

    bool operator==(const Claim&) const = default;
};

struct Claims {
    std::vector<Claim> claims;

    bool operator==(const Claims&) const = default;
};

[[nodiscard]] std::string writeClaims(const Claims& claims);
// Nothing, with `error`, for a damaged file; an empty text is no claims.
[[nodiscard]] std::optional<Claims> parseClaims(const std::string& text, std::string* error);

// The claims with this member's made what the copy's changes and reservations are now: one per
// changed, added or deleted component (`changes`), per component edited and not saved yet
// (`unsaved`), and per reservation. A claim that was there keeps its time; the others' claims
// stay as they are.
[[nodiscard]] Claims withMyClaims(const Claims& current, const std::string& login,
                                  const ChangeSet& changes,
                                  const std::vector<std::string>& unsaved,
                                  const std::vector<std::string>& reserved, int64_t nowMs);

// Another member's claim that keeps this copy from changing the component: one whose version this
// copy has not merged. `commonRevision` is the component's common revision here, empty for none.
[[nodiscard]] const Claim* blockingClaim(const Claims& claims, const std::string& id,
                                         const std::string& myLogin,
                                         const std::string& commonRevision);

// The component and everything that belongs to it (a board's devices and their LEDs), for a
// reservation of a whole board or string.
[[nodiscard]] std::vector<std::string> withDescendants(const model::Game& game,
                                                       const std::string& id);

} // namespace ppucconfig::team
