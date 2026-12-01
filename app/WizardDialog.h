#pragma once

#include <QDialog>

#include <filesystem>
#include <map>
#include <optional>
#include <string>

#include "model/Game.h"
#include "wizard/GameBuilder.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QStackedWidget;
class QTableWidget;

namespace ppucconfig::app {

// A new game from the operator manual, as config-tool's wizard made one: copy the prompt into an
// AI chat with the manual's switch, lamp and solenoid pages, paste the JSON it answers with (and
// add the location pages if there are any), check what will be created, and create it. The JSON
// is the contract: anything that produces it will do.
class WizardDialog : public QDialog {
    Q_OBJECT

public:
    explicit WizardDialog(QWidget* parent = nullptr);

    // What the steps do, for the tests too.
    void setJson(const QString& json);
    void setLocationPage(const std::string& kind, const std::filesystem::path& file);
    // Reads the JSON and shows what will be created; false, with the errors shown, when it
    // cannot be read.
    bool preview();
    // The game, once the preview was accepted.
    [[nodiscard]] std::optional<model::Game> takeGame();
    [[nodiscard]] QString prompt() const;
    [[nodiscard]] QStringList errors() const { return m_errors; }
    [[nodiscard]] const std::optional<wizard::WizardBuild>& build() const { return m_build; }

private:
    QWidget* createInputPage();
    QWidget* createPreviewPage();
    void showPreview();

    QStackedWidget* m_pages = nullptr;
    QComboBox* m_platform = nullptr;
    QPlainTextEdit* m_prompt = nullptr;
    QPlainTextEdit* m_json = nullptr;
    QLabel* m_errorLabel = nullptr;
    std::map<std::string, QLineEdit*> m_locationEdits;
    QLabel* m_heading = nullptr;
    QLabel* m_willCreate = nullptr;
    QTableWidget* m_boards = nullptr;
    QTableWidget* m_flippers = nullptr;
    QLabel* m_notes = nullptr;
    QStringList m_errors;
    std::optional<wizard::WizardBuild> m_build;
};

} // namespace ppucconfig::app
