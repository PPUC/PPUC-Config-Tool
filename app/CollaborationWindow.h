#pragma once

#include <QDialog>
#include <QString>

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

#include "model/Game.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

namespace ppucconfig::app {

// File -> Work on Rules Together: the steps to let someone work on a custom game's rules without
// the machine, each with its button. The rules are shared in a private git repository, the table
// as a small package, and both play together in VPX in the browser (PPUC/vpinball-web). The
// window runs no git and signs in nowhere: inviting happens on the repository's page, with the
// author's own account.
class CollaborationWindow final : public QDialog {
    Q_OBJECT

public:
    struct Project {
        const model::Game* game = nullptr;
        // The project folder; nothing for a project file, or one never saved.
        std::optional<std::filesystem::path> folder;
    };
    // `makePackage` writes the variant's table package, asking where, and gives the file; nothing
    // when it was not written.
    CollaborationWindow(std::function<Project()> project,
                        std::function<std::optional<std::filesystem::path>(
                            const std::string& variantId, bool withoutPacks)>
                            makePackage,
                        QWidget* parent = nullptr);

    // Reads the project and its repository again: also when the window becomes the active one,
    // since git is used outside of it.
    void refresh();

Q_SIGNALS:
    void saveAsFolderRequested();
    void handbookRequested();

protected:
    void changeEvent(QEvent* event) override;

private:
    void updateAddress();
    void updateInvitation();
    void makePackage();
    [[nodiscard]] QString address() const;

    std::function<Project()> m_project;
    std::function<std::optional<std::filesystem::path>(const std::string&, bool)> m_makePackage;

    QLabel* m_folder = nullptr;
    QPushButton* m_saveAsFolder = nullptr;
    QLabel* m_repository = nullptr;
    QLineEdit* m_address = nullptr;
    QPushButton* m_newRepository = nullptr;
    QPushButton* m_openRepository = nullptr;
    QPlainTextEdit* m_commands = nullptr;
    QPushButton* m_invite = nullptr;
    QComboBox* m_variant = nullptr;
    QCheckBox* m_withoutPacks = nullptr;
    QPushButton* m_package = nullptr;
    QLabel* m_packageFile = nullptr;
    QPlainTextEdit* m_invitation = nullptr;
    QString m_shownFor;
    QString m_madeText;
};

} // namespace ppucconfig::app
