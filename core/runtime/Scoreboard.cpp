#include "runtime/Scoreboard.h"

#include <algorithm>
#include <map>
#include <set>

#include "io/Yaml.h"
#include "model/Schema.h"
#include "project/ProjectFile.h"
#include "runtime/Variants.h"

namespace ppucconfig::runtime {

using model::Component;
using model::ComponentKind;
using value::Value;

namespace {

bool isNameChar(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// Every {prefix.NAME} in a text.
void placeholders(const std::string& text, const std::string& prefix,
                  std::vector<std::string>& names)
{
    const std::string open = "{" + prefix + ".";
    for (std::size_t pos = text.find(open); pos != std::string::npos;
         pos = text.find(open, pos + 1)) {
        std::size_t end = pos + open.size();
        while (end < text.size() && isNameChar(text[end])) {
            ++end;
        }
        if (end > pos + open.size()) {
            names.push_back(text.substr(pos + open.size(), end - pos - open.size()));
        }
    }
}

void addUnique(std::vector<std::string>& list, const std::string& item)
{
    if (!item.empty() && std::find(list.begin(), list.end(), item) == list.end()) {
        list.push_back(item);
    }
}

// Every scalar text of a field, for its placeholders.
void texts(const Value& value, std::vector<std::string>& out)
{
    if (value.isScalar()) {
        out.push_back(value.text());
    }
    for (const Value& item : value.items()) {
        texts(item, out);
    }
    for (const auto& [key, member] : value.members()) {
        texts(member, out);
    }
}

// The literal names a rule's Lua sets: kit.scoreboard.set("NAME" and ppuc.scoreboardSet("NAME".
std::set<std::string> namesSetIn(const std::string& lua)
{
    std::set<std::string> names;
    for (const std::string call : {"kit.scoreboard.set(", "ppuc.scoreboardSet("}) {
        for (std::size_t pos = lua.find(call); pos != std::string::npos;
             pos = lua.find(call, pos + 1)) {
            std::size_t at = pos + call.size();
            while (at < lua.size() && (lua[at] == ' ' || lua[at] == '\t')) {
                ++at;
            }
            if (at >= lua.size() || (lua[at] != '"' && lua[at] != '\'')) {
                continue;
            }
            const char quote = lua[at];
            const std::size_t end = lua.find(quote, at + 1);
            if (end != std::string::npos) {
                names.insert(lua.substr(at + 1, end - at - 1));
            }
        }
    }
    return names;
}

} // namespace

bool kitSetsScoreboardValue(const std::string& name)
{
    // ppuc/lua/kit: 0147 (mode, mode_RRGGBB, clock, clock_low, language), 0183/0184/0187 (the
    // tips and the lines).
    static const std::set<std::string> kit = {
        "mode",  "clock",         "clock_low",    "language",   "tip",      "tip_title",
        "lines_1", "lines_player", "lines_ball", "ball_line"};
    if (kit.count(name)) {
        return true;
    }
    // mode_RRGGBB: the running mode's name in its colour.
    if (name.size() == 11 && name.rfind("mode_", 0) == 0) {
        return std::all_of(name.begin() + 5, name.end(), [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
        });
    }
    return false;
}

ScoreboardFacts scoreboardFacts(const model::Game& game, const std::string& variantId)
{
    ScoreboardFacts facts;
    const model::Game resolved = resolveVariant(game, variantId);
    std::set<std::string> have;
    const model::Asset* layoutAsset = nullptr;
    for (const model::Asset& asset : resolved.assets()) {
        if (asset.path.rfind(kScoreboardFolder, 0) == 0) {
            have.insert(asset.path.substr(std::string(kScoreboardFolder).size()));
        }
        if (asset.path == kScoreboardFile) {
            layoutAsset = &asset;
        }
    }
    if (!layoutAsset) {
        return facts;
    }
    facts.present = true;
    const std::optional<std::string> text = project::readAsset(*layoutAsset);
    if (!text) {
        facts.error = "scoreboard.yaml cannot be read";
        return facts;
    }
    const io::YamlParseResult parsed = io::parseYaml(*text);
    const Value* root = parsed.error.empty() ? parsed.document.find("scoreboard") : nullptr;
    if (!root || !root->isMap()) {
        facts.error = parsed.error.empty() ? "scoreboard.yaml has no scoreboard:" : parsed.error;
        return facts;
    }
    if (const Value* size = root->find("size"); size && size->items().size() == 2) {
        facts.width = static_cast<int>(size->items()[0].toInteger().value_or(0));
        facts.height = static_cast<int>(size->items()[1].toInteger().value_or(0));
    }
    for (const char* key : {"frame", "idle", "font"}) {
        if (const Value* file = root->find(key); file && file->isScalar()) {
            addUnique(facts.files, file->text());
        }
    }

    std::map<std::string, ScoreboardValue> values;
    std::vector<std::string> order;
    const auto value = [&](const std::string& name) -> ScoreboardValue& {
        auto it = values.find(name);
        if (it == values.end()) {
            order.push_back(name);
            it = values.emplace(name, ScoreboardValue{name, 0, 0, {}, false}).first;
        }
        return it->second;
    };
    if (const Value* fields = root->find("fields"); fields && fields->isList()) {
        for (const Value& field : fields->items()) {
            ++facts.fields;
            std::vector<std::string> all;
            texts(field, all);
            std::vector<std::string> names;
            for (const std::string& each : all) {
                placeholders(each, "value", names);
                std::vector<std::string> players;
                placeholders(each, "player", players);
                for (const std::string& name : players) {
                    addUnique(facts.playerVariables, name);
                }
                std::vector<std::string> balls;
                placeholders(each, "ball", balls);
                for (const std::string& name : balls) {
                    addUnique(facts.ballVariables, name);
                }
            }
            std::sort(names.begin(), names.end());
            names.erase(std::unique(names.begin(), names.end()), names.end());
            for (const std::string& name : names) {
                ++value(name).shown;
            }
            if (const Value* unless = field.find("unless"); unless && unless->isScalar()) {
                ++value(unless->text()).hides;
            }
            if (const Value* source = field.find("source"); source && source->isScalar()) {
                const std::string& from = source->text();
                if (from.rfind("player.", 0) == 0) {
                    addUnique(facts.playerVariables, from.substr(7));
                } else if (from.rfind("ball.", 0) == 0) {
                    addUnique(facts.ballVariables, from.substr(5));
                } else if (from.rfind("value.", 0) == 0) {
                    ++value(from.substr(6)).shown;
                }
            }
            for (const char* key : {"on", "off", "image"}) {
                if (const Value* file = field.find(key); file && file->isScalar()) {
                    addUnique(facts.files, file->text());
                }
            }
        }
    }
    if (const Value* translations = root->find("translations"); translations) {
        for (const auto& [language, unused] : translations->members()) {
            addUnique(facts.languages, language);
        }
    }
    if (const Value* callouts = root->find("callouts"); callouts) {
        if (const Value* spots = callouts->find("spots"); spots) {
            for (const auto& [spot, unused] : spots->members()) {
                addUnique(facts.spots, spot);
            }
        }
    }
    for (const std::string& file : facts.files) {
        if (!have.count(file)) {
            facts.missing.push_back(file);
        }
    }

    // Where the rules set them.
    for (const Component* rule : resolved.ofKind(ComponentKind::Rule)) {
        const auto lua = rule->attachments.find("lua");
        if (lua == rule->attachments.end()) {
            continue;
        }
        const std::set<std::string> named = namesSetIn(lua->second);
        for (auto& [name, entry] : values) {
            if (named.count(name)) {
                entry.setBy.push_back(model::textField(rule->fields, "title"));
            }
        }
    }
    for (const std::string& name : order) {
        ScoreboardValue entry = values[name];
        entry.byKit = kitSetsScoreboardValue(name);
        facts.values.push_back(std::move(entry));
    }
    return facts;
}

} // namespace ppucconfig::runtime
