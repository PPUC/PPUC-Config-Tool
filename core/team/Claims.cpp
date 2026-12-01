#include "team/Claims.h"

#include <algorithm>
#include <map>
#include <set>

#include "io/Json.h"

namespace ppucconfig::team {

using value::Value;

std::string writeClaims(const Claims& claims)
{
    Value list = Value::list();
    for (const Claim& claim : claims.claims) {
        Value entry = Value::map();
        entry.set("id", Value::string(claim.id));
        entry.set("login", Value::string(claim.login));
        entry.set("since", Value::integer(claim.sinceMs));
        if (claim.reserved) {
            entry.set("reserved", Value::boolean(true));
        }
        if (!claim.revision.empty()) {
            entry.set("revision", Value::string(claim.revision));
        }
        list.push(std::move(entry));
    }
    Value document = Value::map();
    document.set("claims", std::move(list));
    return io::writeJson(document);
}

std::optional<Claims> parseClaims(const std::string& text, std::string* error)
{
    Claims claims;
    if (text.find_first_not_of(" \t\r\n") == std::string::npos) {
        return claims;
    }
    const io::YamlParseResult parsed = io::parseJson(text);
    const Value* list = parsed.error.empty() ? parsed.document.find("claims") : nullptr;
    if (!list || !list->isList()) {
        *error = "claims.json cannot be read" + (parsed.error.empty() ? "" : ": " + parsed.error);
        return std::nullopt;
    }
    for (const Value& entry : list->items()) {
        Claim claim;
        claim.id = model::textField(entry, "id");
        claim.login = model::textField(entry, "login");
        claim.sinceMs = model::intField(entry, "since");
        const Value* reserved = entry.find("reserved");
        claim.reserved = reserved && reserved->toBool().value_or(false);
        claim.revision = model::textField(entry, "revision");
        if (!claim.id.empty() && !claim.login.empty()) {
            claims.claims.push_back(std::move(claim));
        }
    }
    return claims;
}

Claims withMyClaims(const Claims& current, const std::string& login, const ChangeSet& changes,
                    const std::vector<std::string>& unsaved,
                    const std::vector<std::string>& reserved, int64_t nowMs)
{
    std::map<std::string, Claim> mine;
    auto claim = [&](const std::string& id, const std::string& revision, bool reservation) {
        Claim& entry = mine[id];
        entry.id = id;
        entry.login = login;
        entry.revision = revision;
        entry.reserved = entry.reserved || reservation;
    };
    for (const auto& [id, revision] : changes.changed) {
        claim(id, revision, false);
    }
    for (const auto& [id, revision] : changes.deleted) {
        claim(id, std::string(), false);
    }
    // An edit not saved yet has no revision: the claim says "working on it".
    for (const std::string& id : unsaved) {
        claim(id, std::string(), false);
    }
    for (const std::string& id : reserved) {
        if (!mine.count(id)) {
            claim(id, std::string(), true);
        }
    }

    Claims result;
    for (const Claim& existing : current.claims) {
        if (existing.login != login) {
            result.claims.push_back(existing);
            continue;
        }
        const auto it = mine.find(existing.id);
        if (it != mine.end()) {
            it->second.sinceMs = existing.sinceMs;
        }
    }
    for (auto& [id, entry] : mine) {
        if (entry.sinceMs == 0) {
            entry.sinceMs = nowMs;
        }
        result.claims.push_back(entry);
    }
    return result;
}

const Claim* blockingClaim(const Claims& claims, const std::string& id, const std::string& myLogin,
                           const std::string& commonRevision)
{
    for (const Claim& claim : claims.claims) {
        if (claim.id != id || claim.login == myLogin) {
            continue;
        }
        // Merged their version: it is common here, and a further change is a new version.
        if (!claim.revision.empty() && claim.revision == commonRevision) {
            continue;
        }
        return &claim;
    }
    return nullptr;
}

std::vector<std::string> withDescendants(const model::Game& game, const std::string& id)
{
    std::vector<std::string> ids = {id};
    std::set<std::string> found = {id};
    for (bool grew = true; grew;) {
        grew = false;
        for (const model::Component& component : game.components()) {
            const std::string_view parentKey = model::kindInfo(component.kind).parentKey;
            const Value* parent = parentKey.empty() ? nullptr : component.fields.find(parentKey);
            if (parent && parent->isString() && found.count(parent->text()) &&
                found.insert(component.id).second) {
                ids.push_back(component.id);
                grew = true;
            }
        }
    }
    return ids;
}

} // namespace ppucconfig::team
