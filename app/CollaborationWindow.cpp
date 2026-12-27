#include "CollaborationWindow.h"

#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QEvent>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>

#include "ComponentEditor.h"
#include "io/Utf8Path.h"
#include "project/GitRemote.h"
#include "runtime/Variants.h"

namespace ppucconfig::app {

namespace {

const QString kBrowserVpx = QStringLiteral("https://ppuc.github.io/vpinball-web/");

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

QLabel* textLabel(const QString& text, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setWordWrap(true);
    return label;
}

QHBoxLayout* buttonRow(std::initializer_list<QWidget*> widgets)
{
    auto* row = new QHBoxLayout;
    for (QWidget* widget : widgets) {
        row->addWidget(widget);
    }
    row->addStretch(1);
    return row;
}

} // namespace

CollaborationWindow::CollaborationWindow(
    std::function<Project()> project,
    std::function<std::optional<std::filesystem::path>(const std::string&, bool)> makePackage,
    QWidget* parent)
    : QDialog(parent), m_project(std::move(project)), m_makePackage(std::move(makePackage))
{
    setObjectName(QStringLiteral("collaboration"));
    setWindowTitle(tr("Work on Rules Together"));
    auto* outer = new QVBoxLayout(this);
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* page = new QWidget(scroll);
    auto* layout = new QVBoxLayout(page);
    scroll->setWidget(page);
    outer->addWidget(scroll, 1);

    layout->addWidget(textLabel(
        tr("Someone else can work on the rules and play them in the browser, without the machine "
           "and without installing Visual Pinball X. They need two things from you: the rules, "
           "from a private git repository, and the table, as a file."),
        page));

    auto* folderBox = new QGroupBox(tr("1. The Project Folder"), page);
    auto* folderLayout = new QVBoxLayout(folderBox);
    m_folder = textLabel({}, folderBox);
    m_folder->setObjectName(QStringLiteral("folder"));
    m_saveAsFolder = new QPushButton(tr("Save As Project Folder..."), folderBox);
    connect(m_saveAsFolder, &QPushButton::clicked, this,
            &CollaborationWindow::saveAsFolderRequested);
    folderLayout->addWidget(m_folder);
    folderLayout->addLayout(buttonRow({m_saveAsFolder}));
    layout->addWidget(folderBox);

    auto* repositoryBox = new QGroupBox(tr("2. The Private Git Repository"), page);
    auto* repositoryLayout = new QVBoxLayout(repositoryBox);
    m_repository = textLabel({}, repositoryBox);
    m_repository->setObjectName(QStringLiteral("repository"));
    m_address = new QLineEdit(repositoryBox);
    m_address->setObjectName(QStringLiteral("address"));
    m_address->setPlaceholderText(QStringLiteral("https://github.com/<name>/<game>"));
    connect(m_address, &QLineEdit::textChanged, this, &CollaborationWindow::updateAddress);
    m_newRepository = new QPushButton(tr("New Repository on GitHub..."), repositoryBox);
    m_newRepository->setToolTip(tr("Opens GitHub in your browser. Choose Private there."));
    connect(m_newRepository, &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/new")));
    });
    m_openRepository = new QPushButton(tr("Open the Repository"), repositoryBox);
    connect(m_openRepository, &QPushButton::clicked, this,
            [this] { QDesktopServices::openUrl(QUrl(address())); });
    m_commands = new QPlainTextEdit(repositoryBox);
    m_commands->setObjectName(QStringLiteral("commands"));
    m_commands->setReadOnly(true);
    m_commands->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_commands->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_commands->setFixedHeight(m_commands->fontMetrics().lineSpacing() * 8);
    repositoryLayout->addWidget(m_repository);
    repositoryLayout->addWidget(m_address);
    repositoryLayout->addLayout(buttonRow({m_newRepository, m_openRepository}));
    repositoryLayout->addWidget(m_commands);
    layout->addWidget(repositoryBox);

    auto* inviteBox = new QGroupBox(tr("3. Invite"), page);
    auto* inviteLayout = new QVBoxLayout(inviteBox);
    inviteLayout->addWidget(textLabel(
        tr("Invite the others on the repository's page, with your own account: Add people, by "
           "their GitHub name. They can read and change the whole project."),
        inviteBox));
    m_invite = new QPushButton(tr("Invite on GitHub..."), inviteBox);
    m_invite->setObjectName(QStringLiteral("invite"));
    connect(m_invite, &QPushButton::clicked, this, [this] {
        QDesktopServices::openUrl(QUrl(address() + QStringLiteral("/settings/access")));
    });
    inviteLayout->addLayout(buttonRow({m_invite}));
    layout->addWidget(inviteBox);

    auto* tableBox = new QGroupBox(tr("4. The Table"), page);
    auto* tableLayout = new QVBoxLayout(tableBox);
    tableLayout->addWidget(textLabel(
        tr("The table is not in the repository, so pass it on yourself, as a link to your cloud "
           "storage say. Make the package again when the table, the wiring or the scoreboard "
           "changed; the rules come from the repository. Tables and media are often the work of "
           "others: ask before you pass them on."),
        tableBox));
    m_variant = new QComboBox(tableBox);
    m_variant->setObjectName(QStringLiteral("variant"));
    m_withoutPacks = new QCheckBox(tr("Without packs"), tableBox);
    m_withoutPacks->setChecked(true);
    m_withoutPacks->setToolTip(tr("Leaves out the PUP and AltSound packs: a small package, for "
                                  "someone who works on the rules."));
    m_package = new QPushButton(tr("Make the Table Package..."), tableBox);
    m_package->setObjectName(QStringLiteral("package"));
    connect(m_package, &QPushButton::clicked, this, &CollaborationWindow::makePackage);
    connect(m_variant, &QComboBox::currentIndexChanged, this,
            &CollaborationWindow::updateInvitation);
    m_packageFile = textLabel({}, tableBox);
    m_packageFile->setObjectName(QStringLiteral("packageFile"));
    m_packageFile->setTextInteractionFlags(Qt::TextSelectableByMouse);
    tableLayout->addLayout(buttonRow({m_variant, m_withoutPacks, m_package}));
    tableLayout->addWidget(m_packageFile);
    layout->addWidget(tableBox);

    auto* testBox = new QGroupBox(tr("5. Try It in the Browser"), page);
    auto* testLayout = new QVBoxLayout(testBox);
    testLayout->addWidget(textLabel(
        tr("Do once what the others will do. In Chrome or Edge, choose the project folder with "
           "\"PPUC rules from a project\", then open the package with \"Open table file\". "
           "Nothing is uploaded: the page plays the files of your computer."),
        testBox));
    auto* browser = new QPushButton(tr("Open VPX in the Browser"), testBox);
    connect(browser, &QPushButton::clicked, this,
            [] { QDesktopServices::openUrl(QUrl(kBrowserVpx)); });
    testLayout->addLayout(buttonRow({browser}));
    layout->addWidget(testBox);

    auto* passBox = new QGroupBox(tr("6. Pass It On"), page);
    auto* passLayout = new QVBoxLayout(passBox);
    passLayout->addWidget(textLabel(
        tr("A text for the others. Put the link to the table package in, and change what you "
           "like."),
        passBox));
    m_invitation = new QPlainTextEdit(passBox);
    m_invitation->setObjectName(QStringLiteral("invitation"));
    m_invitation->setMinimumHeight(m_invitation->fontMetrics().lineSpacing() * 14);
    auto* copy = new QPushButton(tr("Copy the Text"), passBox);
    copy->setObjectName(QStringLiteral("copyInvitation"));
    connect(copy, &QPushButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(m_invitation->toPlainText());
    });
    passLayout->addWidget(m_invitation);
    passLayout->addLayout(buttonRow({copy}));
    layout->addWidget(passBox);
    layout->addStretch(1);

    auto* handbook = new QPushButton(tr("Handbook"), this);
    connect(handbook, &QPushButton::clicked, this, &CollaborationWindow::handbookRequested);
    auto* close = new QPushButton(tr("Close"), this);
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    for (QPushButton* button : findChildren<QPushButton*>()) {
        button->setAutoDefault(false);
    }
    auto* bottom = new QHBoxLayout;
    bottom->addWidget(handbook);
    bottom->addStretch(1);
    bottom->addWidget(close);
    outer->addLayout(bottom);
    resize(760, 820);
    refresh();
}

QString CollaborationWindow::address() const
{
    return fromUtf8(project::webAddress(m_address->text().trimmed().toStdString()));
}

void CollaborationWindow::refresh()
{
    const Project shown = m_project();
    m_folder->setText(
        shown.folder
            ? tr("%1: the rules are files of their own in it, as git needs them.")
                  .arg(fromUtf8(io::utf8FromPath(*shown.folder)))
            : tr("The project is not a project folder yet. Save it as one: each rule is a file "
                 "of its own then, and changes of several people can be put together."));
    m_saveAsFolder->setVisible(!shown.folder);
    m_saveAsFolder->setEnabled(shown.game != nullptr);

    const project::ProjectRepository repository =
        shown.folder ? project::projectRepository(*shown.folder) : project::ProjectRepository();
    const QString key = shown.folder ? fromUtf8(io::utf8FromPath(*shown.folder)) : QString();
    if (key != m_shownFor) {
        m_shownFor = key;
        m_address->clear();
        m_madeText.clear();
    }
    const QString own = fromUtf8(repository.webAddress);
    if (!own.isEmpty()) {
        m_address->setText(own);
        m_repository->setText(tr("The project is in this repository. It has to be private: "
                                 "GitHub shows that beside its name."));
    } else if (!repository.folder.empty()) {
        m_repository->setText(tr("The project is in a git repository on this computer only. Make "
                                 "a private one on GitHub, put its address here, and run these "
                                 "commands."));
    } else {
        m_repository->setText(tr("The project is in no git repository yet. Make a private one on "
                                 "GitHub, put its address here, and run these commands. GitHub "
                                 "Desktop does the same without commands."));
    }
    m_address->setReadOnly(!own.isEmpty());
    m_newRepository->setVisible(own.isEmpty());
    m_commands->setVisible(own.isEmpty());
    m_commands->setProperty("inRepository", !repository.folder.empty());
    m_commands->setProperty("folder", key);

    const QString chosen = m_variant->currentData().toString();
    {
        const QSignalBlocker blocker(m_variant);
        m_variant->clear();
        if (shown.game) {
            for (const model::Component* variant : runtime::variants(*shown.game)) {
                // The rules of a ROM game are the ROM's.
                if (runtime::variantEngine(*variant) == "script") {
                    m_variant->addItem(ComponentEditor::componentLabel(*variant),
                                       fromUtf8(variant->id));
                }
            }
        }
        m_variant->setCurrentIndex(std::max(0, m_variant->findData(chosen)));
    }
    const bool playable = m_variant->count() > 0;
    m_package->setEnabled(shown.folder && playable);
    m_packageFile->setText(playable ? m_madeText
                                    : tr("The project has no custom game (a variant with the "
                                         "engine script): its rules are in the ROM."));
    m_packageFile->setVisible(!m_packageFile->text().isEmpty());
    updateAddress();
}

void CollaborationWindow::updateAddress()
{
    const QString page = address();
    m_openRepository->setEnabled(!page.isEmpty());
    m_invite->setEnabled(!page.isEmpty());
    QStringList lines;
    lines << QStringLiteral("cd \"%1\"").arg(m_commands->property("folder").toString());
    if (!m_commands->property("inRepository").toBool()) {
        lines << QStringLiteral("git init -b main") << QStringLiteral("git add .")
              << QStringLiteral("git commit -m \"The project\"");
    }
    lines << QStringLiteral("git remote add origin %1.git")
                 .arg(page.isEmpty() ? m_address->placeholderText() : page)
          << QStringLiteral("git push -u origin HEAD");
    m_commands->setPlainText(lines.join(QLatin1Char('\n')));
    updateInvitation();
}

void CollaborationWindow::updateInvitation()
{
    // Edited by the user: their text stays.
    if (m_invitation->document()->isModified()) {
        return;
    }
    const QString page = address();
    m_invitation->setPlainText(
        tr("Work with me on the rules of %1. You need no pinball machine for it.\n"
           "\n"
           "Once:\n"
           "1. Accept the invitation GitHub sent you, and clone the repository, with GitHub "
           "Desktop say: %2\n"
           "2. Download the table package, and leave it zipped: %3\n"
           "\n"
           "To play, in Chrome or Edge:\n"
           "1. Open %4\n"
           "2. \"PPUC rules from a project\": choose the folder of the repository.\n"
           "3. \"Open table file\": choose the table package. 5 is a coin, 1 starts a game.\n"
           "\n"
           "To change a rule:\n"
           "1. Get the newest rules first (Pull).\n"
           "2. The rules are the .lua files in project/rules. Change one in a text editor and "
           "save it.\n"
           "3. Leave the table. Click \"PPUC rules again\", then open the table package again: it "
           "plays the new rule.\n"
           "4. Commit and push the change.\n"
           "\n"
           "The table package is only for you, please do not pass it on.")
            .arg(m_variant->currentText(),
                 page.isEmpty() ? tr("<address of the repository>") : page,
                 tr("<link to the table package>"), kBrowserVpx));
    m_invitation->document()->setModified(false);
}

void CollaborationWindow::makePackage()
{
    const QByteArray id = m_variant->currentData().toString().toUtf8();
    const std::optional<std::filesystem::path> file =
        m_makePackage(id.toStdString(), m_withoutPacks->isChecked());
    if (!file) {
        return;
    }
    const QString path = fromUtf8(io::utf8FromPath(*file));
    m_madeText = tr("%1 (%2)").arg(path, QLocale().formattedDataSize(QFileInfo(path).size()));
    m_packageFile->setText(m_madeText);
    m_packageFile->setVisible(true);
}

void CollaborationWindow::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (event->type() == QEvent::ActivationChange && isActiveWindow()) {
        refresh();
    }
}

} // namespace ppucconfig::app
