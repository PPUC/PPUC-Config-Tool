#pragma once

#include <QPointer>
#include <QSize>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <memory>
#include <string>

#include "edit/History.h"
#include "model/Game.h"
#include "runtime/Scoreboard.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProcess;
class QSpinBox;
class QTableWidget;
class QScreen;
class QTemporaryDir;
class QTimer;
class QVBoxLayout;

namespace ppucconfig::app {

class ZoomPicture;

// A custom game's page "Scoreboard": its scoreboard as ppuc draws it, through ppuc's own
// ppuc-scoreboard-preview, with the players, the ball, the values the rules set and a callout
// made up here; what the layout shows (each value and where the rules set it, the player and
// ball variables), the files it names, and its scoreboard.yaml to edit. A change is an edit
// command.
class ScoreboardPage : public QWidget {
    Q_OBJECT

public:
    ScoreboardPage(const model::Game* game, std::string variantId,
                   std::function<void(edit::Command)> handler, QWidget* parent = nullptr);
    ~ScoreboardPage() override;

    [[nodiscard]] const runtime::ScoreboardFacts& facts() const { return m_facts; }
    // ppuc-scoreboard-preview's arguments for what the controls say, after the game folder and
    // the PNG.
    [[nodiscard]] QStringList previewArguments() const;
    // Draws the preview now; false when there is no program or no scoreboard.
    bool renderPreview();
    [[nodiscard]] bool isRendering() const;
    [[nodiscard]] ZoomPicture* picture() const { return m_picture; }
    // The preview over the whole of a screen (the backbox's, where there are several), drawn
    // at that screen's size; Escape or a click closes it.
    void showFullScreen(QScreen* screen);
    [[nodiscard]] QWidget* fullScreenWindow() const { return m_fullScreen; }
    [[nodiscard]] QTableWidget* valueTable() const { return m_values; }
    // scoreboard.yaml replaced with the text, as the editor's Apply does; false (and nothing
    // changed, the parser's `error`) when it is no YAML.
    bool applyLayout(const QString& text, QString* error = nullptr);

Q_SIGNALS:
    // Asks for the variant's Media page (to add the scoreboard's files).
    void mediaRequested();

private:
    void createPreview(QWidget* parent, QVBoxLayout* layout);
    void createFacts(QVBoxLayout* layout);
    void editLayout();
    // The variant's scoreboard files, written into the preview's game folder once.
    bool writePreviewFolder();
    [[nodiscard]] std::string layoutText() const;

    const model::Game* m_game;
    std::string m_variantId;
    std::function<void(edit::Command)> m_handler;
    runtime::ScoreboardFacts m_facts;

    ZoomPicture* m_picture = nullptr;
    QLabel* m_status = nullptr;
    QSpinBox* m_players = nullptr;
    QSpinBox* m_current = nullptr;
    QSpinBox* m_ball = nullptr;
    QCheckBox* m_attract = nullptr;
    QCheckBox* m_freePlay = nullptr;
    QComboBox* m_language = nullptr;
    QLineEdit* m_callout = nullptr;
    QComboBox* m_spot = nullptr;
    QTableWidget* m_values = nullptr;
    QTableWidget* m_variables = nullptr;
    QTimer* m_timer = nullptr;
    QPointer<QWidget> m_fullScreen;
    // While it is open: the size the preview is drawn at, the full screen's.
    QSize m_drawSize;
    QProcess* m_process = nullptr;
    std::unique_ptr<QTemporaryDir> m_folder;
    // The variant's game folder for ppuc-video-play, and the player while it runs.
    void playVideoModes();
    std::unique_ptr<QTemporaryDir> m_playFolder;
    QProcess* m_player = nullptr;
    bool m_folderWritten = false;
    bool m_again = false;
};

} // namespace ppucconfig::app
