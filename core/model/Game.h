#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "model/TeamState.h"
#include "value/Value.h"

namespace ppucconfig::model {

// What a component is. Each is what a node of config-tool was (docs/DESIGN.md, "Components"),
// so the default_content_deploy importer keeps the Drupal UUIDs. Switch groups, coil-GI mappings
// and mechs, which were fields of the game there, are fields of the game here.
enum class ComponentKind {
    Game,
    Board,
    Switch,
    Output,
    PwmEffect,
    LedString,
    Led,
    LedEffect,
    SwitchMatrix,
    MatrixSwitch,
    LampMatrix,
    MatrixLamp,
    DipSwitch,
    Rule,
};

// A field that holds the ID of another component, or a list of IDs.
struct ReferenceKey {
    std::string_view key;
    ComponentKind target;
    bool list = false;
};

// What the tool knows about a kind, for the project file, the generator and the importers.
struct KindInfo {
    ComponentKind kind;
    // In the project file ("kind") and in messages.
    std::string_view name;
    // The folder of the project part its entries are in.
    std::string_view folder;
    // The reference to what it belongs to: a switch's board, an LED's string. Empty for a kind
    // that belongs to the game. A component whose parent is disabled is left out with it.
    std::string_view parentKey;
    std::vector<ReferenceKey> references;
    // Keys that are the editor's only and never reach the runtime files.
    std::vector<std::string_view> authoringKeys;
};

[[nodiscard]] const std::vector<KindInfo>& kinds();
[[nodiscard]] const KindInfo& kindInfo(ComponentKind kind);
[[nodiscard]] std::string_view kindName(ComponentKind kind);
[[nodiscard]] std::optional<ComponentKind> kindFromName(std::string_view name);
[[nodiscard]] std::string_view kindFolder(ComponentKind kind);

// Keys of every kind that never reach the runtime files.
[[nodiscard]] bool isAuthoringKey(ComponentKind kind, std::string_view key);
// The reference of a kind under the key, if the key is one.
[[nodiscard]] const ReferenceKey* referenceKey(ComponentKind kind, std::string_view key);

// Who changed a component last, and when; as ColorizingDMD's META. The revision is a UUID that
// changes whenever the content does (project/ProjectFile.h stamps it on save), which is what a
// team merge tells changed components by.
struct ChangeInfo {
    std::string revision;
    std::string author;
    // UTC milliseconds since 1970.
    int64_t modifiedMs = 0;
    // The content hash of the revision (contentHash()).
    uint64_t hash = 0;
};

struct Component {
    ComponentKind kind = ComponentKind::Board;
    // A UUID, kept for the component's whole life.
    std::string id;
    ChangeInfo change;
    // The content, keyed as the runtime files key it where it has a runtime form. References to
    // other components are their IDs. A null field stands for what the generator writes there
    // (runtime/RuntimePart.h): an LED string's "lamps", a matrix switch's "board". Keys the tool
    // does not know are kept as they are.
    value::Value fields = value::Value::map();
    // Text that belongs to the component but is no field: a rule's Lua ("lua") and Blockly
    // workspace ("blockly.json"). Stored as entries of their own beside the component's.
    std::map<std::string, std::string> attachments;
};

// A file of the runtime part the tool does not generate: ROMs, translites, music, packs. It is
// copied as it is, from where it was found: an entry of a zip (the project file it came from),
// or a file on disk (a game folder that was imported).
struct Asset {
    // The path in the game folder, with forward slashes ("pinmame/roms/tmwrp_l2.zip").
    std::string path;
    // Either a zip and the entry in it (which may lie below a folder of the zip)...
    std::filesystem::path sourceZip;
    std::string sourceEntry;
    // ... or a file ...
    std::filesystem::path sourceFile;
    // ... or bytes in memory (a file config-tool inlined into its content export).
    std::shared_ptr<const std::string> bytes;
};

class Game {
public:
    Game();

    [[nodiscard]] const std::string& projectId() const { return m_projectId; }
    void setProjectId(std::string id) { m_projectId = std::move(id); }

    // The game itself: title, the top-level settings of io-boards.yaml, game.yaml and ppuc.ini.
    [[nodiscard]] Component& game() { return m_game; }
    [[nodiscard]] const Component& game() const { return m_game; }

    [[nodiscard]] std::vector<Component>& components() { return m_components; }
    [[nodiscard]] const std::vector<Component>& components() const { return m_components; }
    [[nodiscard]] std::vector<const Component*> ofKind(ComponentKind kind) const;
    // The components of a kind whose parent reference names the parent, in order.
    [[nodiscard]] std::vector<const Component*> childrenOf(const std::string& parentId,
                                                           ComponentKind kind) const;
    [[nodiscard]] const Component* find(std::string_view id) const;
    [[nodiscard]] Component* find(std::string_view id);
    Component& add(ComponentKind kind, value::Value fields, std::string id = {});

    // Enabled, and so is everything it belongs to (a switch's board, an LED's string and that
    // string's board).
    [[nodiscard]] bool isActive(const Component& component) const;

    [[nodiscard]] std::vector<Asset>& assets() { return m_assets; }
    [[nodiscard]] const std::vector<Asset>& assets() const { return m_assets; }

    // The title the editor shows: the game's title, or its ROM name.
    [[nodiscard]] std::string title() const;

    // A team project's state; nothing for a solo project.
    [[nodiscard]] std::optional<TeamState>& team() { return m_team; }
    [[nodiscard]] const std::optional<TeamState>& team() const { return m_team; }
    // A team project's common version of each component that changed since, by ID (team/base/
    // in the project file): what a conflict is judged against.
    [[nodiscard]] std::map<std::string, Component>& teamBase() { return m_teamBase; }
    [[nodiscard]] const std::map<std::string, Component>& teamBase() const { return m_teamBase; }
    // The components as the project file has them, as of the last open or save: where a save
    // takes the common version of a component it is the first to change.
    [[nodiscard]] std::map<std::string, Component>& saved() { return m_saved; }
    [[nodiscard]] const std::map<std::string, Component>& saved() const { return m_saved; }

private:
    std::string m_projectId;
    Component m_game;
    std::vector<Component> m_components;
    std::vector<Asset> m_assets;
    std::optional<TeamState> m_team;
    std::map<std::string, Component> m_teamBase;
    std::map<std::string, Component> m_saved;
};

// A new random UUID (version 4), lower case.
[[nodiscard]] std::string newUuid();

// A hash of a component's content: its fields and attachments, not its change information.
[[nodiscard]] uint64_t contentHash(const Component& component);

// The value of a scalar field as a number, or a fallback.
[[nodiscard]] int64_t intField(const value::Value& fields, std::string_view key,
                               int64_t fallback = 0);
[[nodiscard]] std::string textField(const value::Value& fields, std::string_view key);
// Whether a component takes part itself: false only for an explicit "enabled: false".
[[nodiscard]] bool isEnabled(const value::Value& fields);

} // namespace ppucconfig::model
