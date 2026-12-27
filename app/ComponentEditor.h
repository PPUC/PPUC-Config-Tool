#pragma once

#include <QElapsedTimer>
#include <QWidget>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "edit/History.h"
#include "model/Game.h"
#include "project/AssetFields.h"
#include "runtime/Library.h"
#include "validate/Validation.h"

class QCheckBox;
class QFormLayout;
class QLabel;
class QTableWidget;
class QVBoxLayout;

namespace ppucconfig::app {

class BlocklyEditor;
class LuaEditor;

// The fields of one component as a form, built from its kind's schema (model/Schema.h): numbers
// in spin boxes, flags as check boxes, choices and references as lists, a device's port as the
// board's connectors. Fields the schema does not know are shown in a table below, as text. A
// rule's Lua is edited beside its fields.
//
// Every change becomes an edit command handed to the window, which applies it to the game and
// keeps it for undo; the form shows the value already and is not rebuilt for it.
class ComponentEditor : public QWidget {
    Q_OBJECT

public:
    explicit ComponentEditor(QWidget* parent = nullptr);

    // Where the edits go.
    void setEditHandler(std::function<void(edit::Command)> handler);

    // Shows a component of the game (nothing for an empty or unknown ID), for the game one page
    // of its settings (model::gamePages(); empty: the main page). Call again after the game
    // changed other than through this form (undo, an import).
    void show(const model::Game* game, const std::string& id, const std::string& page = {});
    // The issues of the shown component, marked on its fields.
    void setIssues(const std::vector<validate::Issue>& issues);

    [[nodiscard]] const std::string& shownId() const { return m_id; }
    [[nodiscard]] const std::string& shownPage() const { return m_page; }
    // `Show all settings`: whether expert settings and the raw ppuc.ini page are shown
    // (model/Tier.h).
    [[nodiscard]] static bool showAllSettings();
    // A monitor of the machine, as its page lists it.
    struct Monitor {
        int64_t screen = 0;
        QString name;
        int64_t width = 0;
        int64_t height = 0;
    };
    [[nodiscard]] static std::vector<Monitor> monitorsOf(const model::Game& game);
    // The page of the machine or of a variant that has the field ("operation" for
    // ini.Runtime.SwitchMinHoldMs, "tilt" for gameYaml.tilt.switches, "machine" for the
    // machine's own); empty for any other component, or a variant's main page.
    [[nodiscard]] static std::string pageOfField(const model::Component& component,
                                                 const std::string& field);
    // Whether the page edits ppuc.ini: by task (model/IniPages.h).
    [[nodiscard]] static bool isIniPage(const std::string& page);
    // The title of a page of the game's settings, translated.
    [[nodiscard]] static QString pageTitle(const std::string& page);
    // The same for a page of the machine: its "media" are the files the variants share.
    [[nodiscard]] static QString machinePageTitle(const std::string& page);
    // A ppuc.ini section's heading on its page: Backbox is "Stream the display (Remote
    // Backbox)", OutputFilters "Rounded DMD corners", Attract "Attract Mode Slideshow"; others by
    // their name.
    [[nodiscard]] static QString iniSectionTitle(std::string_view section);
    // The widget editing a field, for the widget tests; its object name is the field's key.
    [[nodiscard]] QWidget* fieldWidget(const QString& key) const;
    // The rules editor of a shown rule, or nullptr.
    [[nodiscard]] LuaEditor* luaEditor() const { return m_lua; }
    // The blocks editor of a shown Blockly rule (kept while the window is open), or nullptr.
    [[nodiscard]] BlocklyEditor* blocklyEditor() const { return m_blocks; }
    // Shows a line of the shown rule's Lua.
    void showLuaLine(int line);
    // A start menu card's picture ([Menu] Image or SelectedImage) from the library: a file of
    // the game's folder named as it is, any other copied to the variant's menu/; or from a file.
    bool setMenuImage(const std::string& key, const runtime::LibraryEntry& entry);
    bool setMenuImage(const std::string& key, const std::filesystem::path& file);
    // Scrolls to the widget editing the field and puts the cursor in it; false when the form
    // has none (an expert field hidden, a field of another page).
    bool focusField(const QString& key);

    // The label of a field, translated.
    [[nodiscard]] static QString fieldLabel(model::ComponentKind kind, const std::string& key);
    // A component as the tree and the lists show it: "Switch 23 Left Outlane".
    [[nodiscard]] static QString componentLabel(const model::Component& component);
    [[nodiscard]] static QString kindTitle(model::ComponentKind kind);
    // A board's PCB (its repository, linked, and size) and what to set on it for the RS485 bus,
    // as rich text; empty for a virtual board.
    [[nodiscard]] static QString boardHardwareText(const model::Game& game,
                                                   const model::Component& board);

Q_SIGNALS:
    // A page asks for a component to be shown in its form.
    void openRequested(const std::string& id);
    // `Show all settings` was switched: the raw ppuc.ini page comes or goes.
    void allSettingsChanged();
    // The overview asks for a page of a component (the machine's "machine", ...).
    void openPageRequested(const std::string& id, const std::string& page);
    // The wiring page asks for the wiring diagram.
    void wiringDiagramRequested();
    // The overview's test run: ppuc-pinmame, or Visual Pinball X.
    void playRequested(bool vpx);
    // The overview's count of a step's errors, or warnings: the Issues list shows just those.
    void stepIssuesRequested(int step, bool errors);

private:
    void rebuild();
    void addField(const struct FieldContext& context);
    void addOtherFields();
    void addRuleEditor();
    // A Blockly rule's blocks changed in the blocks editor: they and the Lua they make, as one
    // step (one per change; changes in quick succession are one).
    void blocksEdited(const QString& ruleId, const QString& blocks);
    // A rule's page: its Lua at full height, its fields in a sidebar on the right that can be
    // closed and resized (both kept in the settings). Returns the layout the fields go into;
    // the Lua goes into m_code.
    QVBoxLayout* addRuleSidebar(const model::Component& rule);
    void addSwitchGroups();
    // The machine's monitors (its field "monitors"), for choosing a screen by name.
    void addMonitors();
    void addEmNames();
    void addCoilGiMappings();
    void addIniSettings();
    // A variant's Displays: which of the machine's DMDs the game uses, and how it uses the
    // backbox screen (a virtual DMD, its scoreboard).
    void addVariantDisplays(const value::Value* stored);
    // The project's start page: its checklist (validate/Checklist.h), filled by setIssues.
    void addOverview();
    // The handbooks: the machine's page lists the author's and every variant's player
    // handbook, a variant's page its own (runtime/Handbooks.h).
    void addHandbooks(const model::Component& component);
    // The machine's or a variant's files that never go into git (project/AssetFields.h): the VPX
    // table, the backglass, the PUP and AltSound packs, the ROM; a box each: what it is,
    // Choose..., Copy Into the Project, Clear (a variant: Inherit) and on a variant Deactivate.
    void addVpxTable(const model::Component& component);
    void addAssetBox(const model::Component& component, project::AssetKind kind);
public:
    // A variant's file of the kind deactivated: none for it, whatever the machine has.
    void setAssetDeactivated(const std::string& id, project::AssetKind kind);
    // Sets the component's VPX table (key vpxTable) or B2S backglass (directb2s) to the file (a
    // path relative to the project folder where it lies in it), or clears it.
    void setTableFile(const std::string& id, const std::string& key,
                      const std::optional<std::filesystem::path>& file);
    void setVpxTable(const std::string& id, const std::optional<std::filesystem::path>& file)
    {
        setTableFile(id, "vpxTable", file);
    }
    // Copies the file into the project (project::copyTableIntoProject()) and sets the field to
    // the copy; false, with a message, when it cannot.
    bool copyTableFile(const std::string& id, const std::string& key, const std::filesystem::path& file);
    bool copyVpxTable(const std::string& id, const std::filesystem::path& file)
    {
        return copyTableFile(id, "vpxTable", file);
    }
private:
    // A custom game's kit add-ons (project/KitAddons.h): the project's, each used by the variant
    // or not; added or updated from a folder or a zip, removed when no variant uses it.
    void addKitAddons(const model::Component& variant);
    // Adds or updates the add-on at `source` as one undoable step, used by the variant.
    void addKitAddonFrom(const std::filesystem::path& source);
    // The project's library (runtime/Library.h): every file, with a preview, and where it is used.
    void addLibrary();
    void fillOverview(const std::vector<validate::Issue>& issues);
    // The box that switches `Show all settings`, naming how many settings it hides.
    QCheckBox* makeShowAllToggle(int hidden);
    void addWiring();
    // A button on a lamp matrix that puts its lamps where their numbers say.
    void addLampPlaces(const model::Component& matrix);
    void addCableColors(const model::Component& component, const value::Value* value);
    void emitEdit(edit::Command command);

    const model::Game* m_game = nullptr;
    std::string m_id;
    std::string m_page;
    std::function<void(edit::Command)> m_handler;
    // True while the form is filled, so that filling it is not taken for an edit.
    bool m_filling = false;

    QVBoxLayout* m_layout = nullptr;
    // Where the form and the other fields go: m_layout, or a rule's box of details.
    QVBoxLayout* m_fields = nullptr;
    // Where a rule's Lua goes: beside its sidebar, or m_layout.
    QVBoxLayout* m_code = nullptr;
    // lua-language-server on the workspace of the shown rule's variant (lsp/LuaWorkspace.h),
    // while the project and the variant stay the same; none when it is not installed.
    void connectLanguageServer();
    class LuaLanguageServer* m_server = nullptr;
    std::string m_serverKey;
    std::vector<std::pair<std::string, std::string>> m_serverFiles;
    // The line to show once the rule a definition is in is shown.
    std::string m_lineRule;
    int m_line = 0;
    QWidget* m_content = nullptr;
    QLabel* m_issues = nullptr;
    // The overview's steps, refilled with the issues.
    QWidget* m_overview = nullptr;
    QFormLayout* m_form = nullptr;
    // A board's address switch beside its number; refreshed after each edit.
    class AddressSwitchView* m_address = nullptr;
    class BoardPicture* m_boardPicture = nullptr;
    class QLabel* m_boardHardware = nullptr;
    void refreshAddressSwitch();
    QTableWidget* m_others = nullptr;
    LuaEditor* m_lua = nullptr;
    BlocklyEditor* m_blocks = nullptr;
    QElapsedTimer m_blocksClock;
    std::string m_blocksRule;
    int m_blocksStep = 0;
};

} // namespace ppucconfig::app
