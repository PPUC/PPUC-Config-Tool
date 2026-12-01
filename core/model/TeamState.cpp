#include "model/TeamState.h"

#include "model/Game.h"

namespace ppucconfig::model {

using value::Value;

namespace {

Value strings(const std::vector<std::string>& items)
{
    Value list = Value::list();
    for (const std::string& item : items) {
        list.push(Value::string(item));
    }
    return list;
}

std::vector<std::string> stringsOf(const Value* list)
{
    std::vector<std::string> items;
    if (list && list->isList()) {
        for (const Value& item : list->items()) {
            items.push_back(item.text());
        }
    }
    return items;
}

Value revisions(const std::map<std::string, std::string>& map)
{
    Value result = Value::map();
    for (const auto& [id, revision] : map) {
        result.set(id, Value::string(revision));
    }
    return result;
}

std::map<std::string, std::string> revisionsOf(const Value* map)
{
    std::map<std::string, std::string> result;
    if (map && map->isMap()) {
        for (const Value::Member& member : map->members()) {
            result[member.first] = member.second.text();
        }
    }
    return result;
}

} // namespace

Value teamStateToValue(const TeamState& team)
{
    Value document = Value::map();
    document.set("remote", Value::string(team.remote));
    document.set("owner", Value::string(team.owner));
    document.set("members", strings(team.members));
    document.set("member", Value::string(team.member));
    document.set("snapshotId", Value::string(team.snapshotId));
    document.set("common", revisions(team.common));
    Value sent = Value::list();
    for (const SentPackage& package : team.sent) {
        Value entry = Value::map();
        entry.set("id", Value::string(package.id));
        entry.set("created", Value::integer(package.createdMs));
        entry.set("components", revisions(package.components));
        entry.set("mergedBy", strings(package.mergedBy));
        sent.push(std::move(entry));
    }
    document.set("sent", std::move(sent));
    document.set("mergedPackages", strings(team.mergedPackages));
    Value history = Value::list();
    for (const TeamHistoryEntry& item : team.history) {
        Value entry = Value::map();
        entry.set("packageId", Value::string(item.packageId));
        entry.set("author", Value::string(item.author));
        entry.set("created", Value::integer(item.createdMs));
        entry.set("comment", Value::string(item.comment));
        entry.set("added", strings(item.added));
        entry.set("changed", strings(item.changed));
        entry.set("deleted", strings(item.deleted));
        history.push(std::move(entry));
    }
    document.set("history", std::move(history));
    return document;
}

TeamState teamStateFromValue(const Value& document)
{
    TeamState team;
    team.remote = textField(document, "remote");
    team.owner = textField(document, "owner");
    team.members = stringsOf(document.find("members"));
    team.member = textField(document, "member");
    team.snapshotId = textField(document, "snapshotId");
    team.common = revisionsOf(document.find("common"));
    if (const Value* sent = document.find("sent"); sent && sent->isList()) {
        for (const Value& entry : sent->items()) {
            SentPackage package;
            package.id = textField(entry, "id");
            package.createdMs = intField(entry, "created");
            package.components = revisionsOf(entry.find("components"));
            package.mergedBy = stringsOf(entry.find("mergedBy"));
            team.sent.push_back(std::move(package));
        }
    }
    team.mergedPackages = stringsOf(document.find("mergedPackages"));
    if (const Value* history = document.find("history"); history && history->isList()) {
        for (const Value& entry : history->items()) {
            TeamHistoryEntry item;
            item.packageId = textField(entry, "packageId");
            item.author = textField(entry, "author");
            item.createdMs = intField(entry, "created");
            item.comment = textField(entry, "comment");
            item.added = stringsOf(entry.find("added"));
            item.changed = stringsOf(entry.find("changed"));
            item.deleted = stringsOf(entry.find("deleted"));
            team.history.push_back(std::move(item));
        }
    }
    return team;
}

} // namespace ppucconfig::model
