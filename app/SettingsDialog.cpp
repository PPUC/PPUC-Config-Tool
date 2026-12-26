#include "SettingsDialog.h"

#include "LuaLanguageServer.h"

#include <QComboBox>
#include <QPushButton>
#include <QLineEdit>
#include <QLabel>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QVBoxLayout>

#include <algorithm>

#include "Translations.h"

namespace ppucconfig::app {

SettingsDialog::SettingsDialog(Theme theme, const QString& language, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Settings"));
    setObjectName(QStringLiteral("settingsDialog"));

    auto* appearance = new QGroupBox(tr("Appearance"), this);
    m_theme = new QComboBox(appearance);
    m_theme->addItem(tr("Follow the system"), static_cast<int>(Theme::System));
    m_theme->addItem(tr("Light"), static_cast<int>(Theme::Light));
    m_theme->addItem(tr("Dark"), static_cast<int>(Theme::Dark));
    m_theme->setCurrentIndex(std::max(0, m_theme->findData(static_cast<int>(theme))));
    m_theme->setToolTip(tr("Light or dark whatever the operating system uses, or as it does"));

    m_language = new QComboBox(appearance);
    m_language->addItem(tr("Follow the system"), QString());
    for (const QString& code : availableLanguages()) {
        m_language->addItem(languageName(code), code);
    }
    m_language->setCurrentIndex(std::max(0, m_language->findData(language)));
    m_language->setToolTip(
        tr("Language of the menus, forms and the handbook, from the next start"));

    auto* form = new QFormLayout(appearance);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("Theme"), m_theme);
    form->addRow(tr("Language"), m_language);

    // Run: the programs and the USB stick.
    auto* run = new QGroupBox(tr("Run"), this);
    auto* runForm = new QFormLayout(run);
    runForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto pathRow = [this, run, runForm](QLineEdit*& edit, const QString& label,
                                       const QString& help, bool bundle) {
        edit = new QLineEdit(run);
        edit->setToolTip(help);
        auto* browse = new QPushButton(tr("Choose..."), run);
        connect(browse, &QPushButton::clicked, this, [this, edit, bundle] {
            const QString path =
                bundle ? QFileDialog::getOpenFileName(this, tr("Choose the Program"),
                                                      QStringLiteral("/Applications"))
                       : QFileDialog::getOpenFileName(this, tr("Choose the Program"));
            if (!path.isEmpty()) {
                edit->setText(path);
            }
        });
        auto* row = new QHBoxLayout;
        row->addWidget(edit, 1);
        row->addWidget(browse);
        auto* name = new QLabel(label, run);
        name->setToolTip(help);
        runForm->addRow(name, row);
    };
    pathRow(m_ppuc, tr("ppuc-pinmame"),
            tr("ppuc-pinmame's executable, for Run -> Play With ppuc-pinmame. Empty: the one "
               "on the PATH."),
            false);
    pathRow(m_vpx, tr("Visual Pinball X"),
            tr("Visual Pinball X (on macOS its .app), for Run -> Play In Visual Pinball X. "
               "Empty: the one in Applications or on the PATH. Its PPUC plugin must be "
               "enabled."),
            true);
    m_vpxPrefs = new QLineEdit(run);
    const QString prefsHelp =
        tr("A settings folder of Visual Pinball X's own, given to it with -PrefPath: its "
           "VPinballX.ini, with the PPUC, PUP and AltSound plugins enabled, and plugins/ppuc "
           "with the PPUC plugin. Empty: VPX's usual settings.");
    m_vpxPrefs->setToolTip(prefsHelp);
    m_vpxPrefs->setPlaceholderText(tr("VPX's usual settings"));
    auto* browsePrefs = new QPushButton(tr("Choose..."), run);
    connect(browsePrefs, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getExistingDirectory(
            this, tr("Choose the Settings Folder of Visual Pinball X"), m_vpxPrefs->text());
        if (!path.isEmpty()) {
            m_vpxPrefs->setText(path);
        }
    });
    auto* prefsRow = new QHBoxLayout;
    prefsRow->addWidget(m_vpxPrefs, 1);
    prefsRow->addWidget(browsePrefs);
    auto* prefsLabel = new QLabel(tr("VPX settings folder"), run);
    prefsLabel->setToolTip(prefsHelp);
    runForm->addRow(prefsLabel, prefsRow);
    pathRow(m_luaServer, tr("lua-language-server"),
            tr("lua-language-server, for the rules editor: warnings, what a name is, and going "
               "to where it is defined. Empty: the one on the PATH or from Homebrew. Without it "
               "the editor has its own checks only."),
            false);
    pathRow(m_ffmpeg, tr("ffmpeg"),
            tr("ffmpeg with libx265 and libx264, for Tools -> Convert PUP Pack for "
               "a Machine. Empty: the one "
               "on the PATH or from Homebrew."),
            false);
    m_stickFolder = new QLineEdit(run);
    m_stickFolder->setToolTip(tr("The folder on the USB stick ppuc-menu lists the games of: on "
                                 "zedmdos the stick is /userdata, and ppuc-menu runs with "
                                 "--games-dir /userdata/ppuc."));
    runForm->addRow(tr("Games folder on the stick"), m_stickFolder);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(appearance);
    layout->addWidget(run);
    layout->addStretch(1);
    layout->addWidget(buttons);
    resize(560, sizeHint().height());
    setRunSettings(loadRunSettings());
}

Theme SettingsDialog::theme() const
{
    return static_cast<Theme>(m_theme->currentData().toInt());
}

QString SettingsDialog::language() const
{
    return m_language->currentData().toString();
}

void SettingsDialog::setRunSettings(const RunSettings& run)
{
    m_run = run;
    m_ppuc->setText(run.ppucPinmame);
    m_vpx->setText(run.vpx);
    m_vpxPrefs->setText(run.vpxPrefs);
    m_luaServer->setText(run.luaLanguageServer);
    m_ffmpeg->setText(run.ffmpeg);
    m_stickFolder->setText(run.stickGamesFolder);
    // What would be used when left empty.
    m_ppuc->setPlaceholderText(findPpucPinmame(RunSettings{}));
    m_vpx->setPlaceholderText(findVpx(RunSettings{}));
    const QString server = LuaLanguageServer::find(QString());
    m_luaServer->setPlaceholderText(server.isEmpty() ? tr("not installed") : server);
    const QString ffmpeg = findFfmpeg(RunSettings{});
    m_ffmpeg->setPlaceholderText(ffmpeg.isEmpty() ? tr("not installed") : ffmpeg);
}

RunSettings SettingsDialog::runSettings() const
{
    RunSettings run = m_run;
    run.ppucPinmame = m_ppuc->text().trimmed();
    run.vpx = m_vpx->text().trimmed();
    run.vpxPrefs = m_vpxPrefs->text().trimmed();
    run.luaLanguageServer = m_luaServer->text().trimmed();
    run.ffmpeg = m_ffmpeg->text().trimmed();
    run.stickGamesFolder = m_stickFolder->text().trimmed();
    return run;
}

} // namespace ppucconfig::app
