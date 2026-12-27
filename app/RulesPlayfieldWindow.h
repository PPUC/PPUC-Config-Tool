#pragma once

#include <QTimer>
#include <QWidget>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "PlayfieldPage.h"
#include "model/Game.h"
#include "sim/RulesPreview.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;

namespace ppucconfig::app {

class LuaTextEdit;

// Run -> Rules on the Playfield: a variant's Lua modes beside the playfield. A mode chosen in the
// list runs in ppuc's simulator (sim/RulesPreview.h), and the playfield shows the lamps it lights,
// in their colors, and the switches of the shots it waits for; beside it its texts, values and
// Lua. It follows the project: a rule edited in the main window is shown as it is now. Nothing is
// played here: balls are Visual Pinball X's, with the PPUC plugin.
class RulesPlayfieldWindow : public QWidget {
    Q_OBJECT

public:
    explicit RulesPlayfieldWindow(std::function<const model::Game*()> game,
                                  QWidget* parent = nullptr);
    ~RulesPlayfieldWindow() override;

    // From the project as it is now; the chosen mode stays, and starts again when the rules
    // changed.
    void refresh();
    // The same shortly after the last of several edits (typing in the rules editor).
    void refreshLater();
    // PPUC's game kit in place of the one beside ppuc-pinmame.
    void setKitFolder(const std::filesystem::path& folder) { m_kitFolder = folder; }

    // Shows a mode, "" the attract mode.
    void showMode(const std::string& name);
    // A game just started, without a mode chosen.
    void showGame();
    [[nodiscard]] const std::string& shownMode() const { return m_mode; }
    [[nodiscard]] const sim::RulesPreview* preview() const { return m_preview.get(); }
    [[nodiscard]] const sim::RulesSnapshot& state() const { return m_state; }
    // Moves the time on, as the clock of the window does.
    void advance(int milliseconds);

Q_SIGNALS:
    // A rule to be opened, at a line of its Lua (0: the top).
    void openRequested(const std::string& id, int line);

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    // A device with a place on the playfield.
    struct Device {
        std::string id;
        QString name;
        QPointF at;
        PlayfieldCanvas::Marker marker = PlayfieldCanvas::Marker::Lamp;
        QString label;
        bool isSwitch = false;
        // Of a switch its number, of a lamp those it follows.
        std::vector<int64_t> numbers;
        // Follows three lamps, red, green and blue.
        bool mixed = false;
        // Its own color, where the rules give none.
        QColor color;
    };

    void fillVariants();
    void loadDevices();
    void fillModes();
    void chosen(QTreeWidgetItem* item);
    void showShot(const std::string& name);
    // Starts the rules again and in them the chosen mode.
    void restart();
    void updateDots();
    void updateStatus();
    void updateProblems();
    void showDetails();
    void showLua(const sim::RulesPlace& place);
    [[nodiscard]] QString switchName(int number) const;
    [[nodiscard]] QString lampName(int number) const;
    [[nodiscard]] QString shotLine(const std::string& name) const;

    std::function<const model::Game*()> m_game;
    std::optional<std::filesystem::path> m_kitFolder;
    // The variant as it runs, and its files as the shown run has them.
    std::optional<model::Game> m_resolved;
    std::string m_variantId;
    std::vector<sim::RulesFile> m_files;
    std::unique_ptr<sim::RulesPreview> m_preview;
    sim::RulesSnapshot m_state;
    std::vector<Device> m_devices;
    std::map<int, QString> m_switchNames;
    std::map<int, QString> m_lampNames;
    // The mode shown, or a shot alone, or the start of a game; else the attract mode.
    std::string m_mode;
    bool m_gameOnly = false;
    std::string m_shot;
    // Whether the mode started, and when it ended (virtual time), if it has.
    bool m_started = false;
    std::optional<int64_t> m_endedAt;
    sim::RulesPlace m_place;

    QTimer m_clock;
    QTimer m_later;
    QComboBox* m_variant = nullptr;
    QPushButton* m_again = nullptr;
    QPushButton* m_pause = nullptr;
    QCheckBox* m_onlyOwn = nullptr;
    QLabel* m_notice = nullptr;
    QLineEdit* m_filter = nullptr;
    QTreeWidget* m_modes = nullptr;
    PlayfieldCanvas* m_canvas = nullptr;
    QLabel* m_status = nullptr;
    QLabel* m_device = nullptr;
    QTextBrowser* m_details = nullptr;
    QLabel* m_file = nullptr;
    QPushButton* m_open = nullptr;
    LuaTextEdit* m_lua = nullptr;
    QListWidget* m_problems = nullptr;
};

} // namespace ppucconfig::app
