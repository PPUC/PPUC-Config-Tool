#include "ScoreboardPage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFontDatabase>
#include <QGridLayout>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QScreen>
#include <QToolButton>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QVBoxLayout>

#include "Run.h"
#include "ZoomPicture.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "project/ProjectFile.h"
#include "project/VariantExport.h"
#include "runtime/Variants.h"

namespace ppucconfig::app {

namespace {

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

// Made-up preview values that read as what they stand for.
QString sampleFor(const std::string& name)
{
    if (name == "mode" || (name.size() == 11 && name.rfind("mode_", 0) == 0)) {
        return name == "mode" ? QStringLiteral("Mode") : QString();
    }
    if (name == "clock") {
        return QStringLiteral("0:42");
    }
    return {};
}

// The preview on a whole screen: the picture as large as it fits, black around it.
class FullScreenPreview : public QWidget {
public:
    explicit FullScreenPreview(QWidget* parent)
        : QWidget(parent, Qt::Window | Qt::FramelessWindowHint)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setObjectName(QStringLiteral("scoreboardFullScreen"));
        setWindowTitle(ScoreboardPage::tr("Scoreboard"));
        setCursor(Qt::BlankCursor);
        setToolTip(ScoreboardPage::tr("Escape or a click closes it."));
    }
    void setPicture(const QPixmap& picture)
    {
        m_picture = picture;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), Qt::black);
        if (m_picture.isNull()) {
            return;
        }
        const QSize size = m_picture.size().scaled(this->size(), Qt::KeepAspectRatio);
        const QRect target(QPoint((width() - size.width()) / 2, (height() - size.height()) / 2),
                           size);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawPixmap(target, m_picture);
    }
    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Escape || event->key() == Qt::Key_Space ||
            event->key() == Qt::Key_Return) {
            close();
            return;
        }
        QWidget::keyPressEvent(event);
    }
    void mousePressEvent(QMouseEvent*) override { close(); }

private:
    QPixmap m_picture;
};

} // namespace

void ScoreboardPage::showFullScreen(QScreen* screen)
{
    if (!screen) {
        screen = this->screen();
    }
    if (m_fullScreen) {
        m_fullScreen->close();
    }
    auto* window = new FullScreenPreview(this);
    m_fullScreen = window;
    window->setPicture(m_picture->picture());
    // Drawn at the screen's own pixels, as ppuc draws it there.
    m_drawSize = screen->geometry().size() * screen->devicePixelRatio();
    connect(window, &QObject::destroyed, this, [this] {
        m_drawSize = QSize();
        if (m_timer) {
            m_timer->start();
        }
    });
    window->setGeometry(screen->geometry());
    window->showFullScreen();
    window->activateWindow();
    if (m_timer) {
        m_timer->start();
    }
}

ScoreboardPage::ScoreboardPage(const model::Game* game, std::string variantId,
                               std::function<void(edit::Command)> handler, QWidget* parent)
    : QWidget(parent)
    , m_game(game)
    , m_variantId(std::move(variantId))
    , m_handler(std::move(handler))
    , m_facts(runtime::scoreboardFacts(*game, m_variantId))
{
    setObjectName(QStringLiteral("scoreboardPage"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    if (!m_facts.present) {
        auto* none = new QLabel(
            tr("The game has no scoreboard yet. A scoreboard is a folder scoreboard/ among the "
               "game's files: scoreboard.yaml says what goes where, beside it the frame, the "
               "pictures and the font (ppuc's HANDBOOK, \"The scoreboard\"). Add them on the "
               "game's Media page, as files of the folder scoreboard/."),
            this);
        none->setObjectName(QStringLiteral("noScoreboard"));
        none->setWordWrap(true);
        layout->addWidget(none);
        auto* media = new QPushButton(tr("Open the Media Page"), this);
        connect(media, &QPushButton::clicked, this, &ScoreboardPage::mediaRequested);
        auto* row = new QHBoxLayout;
        row->addWidget(media);
        row->addStretch(1);
        layout->addLayout(row);
        layout->addStretch(1);
        return;
    }
    if (!m_facts.error.empty()) {
        auto* error = new QLabel(
            tr("scoreboard.yaml cannot be read: %1").arg(fromUtf8(m_facts.error)), this);
        error->setObjectName(QStringLiteral("scoreboardError"));
        error->setWordWrap(true);
        error->setStyleSheet(QStringLiteral("color: #b02020"));
        layout->addWidget(error);
    }
    createPreview(this, layout);
    createFacts(layout);

    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    m_timer->setInterval(250);
    connect(m_timer, &QTimer::timeout, this, [this] { renderPreview(); });
    m_timer->start();
}

ScoreboardPage::~ScoreboardPage()
{
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(1000);
    }
    // The page is built again whenever the project is (a save, another
    // program writing it): the video modes' window stays open. Its process
    // and its game folder go to the application until it closes.
    if (m_player) {
        m_player->disconnect(this);
        if (m_player->state() == QProcess::NotRunning) {
            delete m_player;
        } else {
            m_player->setParent(QCoreApplication::instance());
            QTemporaryDir* folder = m_playFolder.release();
            QProcess* player = m_player;
            connect(player, &QProcess::finished, player, [player, folder] {
                delete folder;
                player->deleteLater();
            });
        }
        m_player = nullptr;
    }
}

void ScoreboardPage::createPreview(QWidget* parent, QVBoxLayout* layout)
{
    auto* box = new QGroupBox(tr("As ppuc Draws It"), parent);
    auto* boxLayout = new QVBoxLayout(box);
    m_picture = new ZoomPicture(box);
    m_picture->setObjectName(QStringLiteral("scoreboardPreview"));
    m_picture->setMinimumHeight(280);
    m_picture->setEmptyText(tr("Drawing the scoreboard..."));
    m_picture->setLeftButtonPans(true);
    boxLayout->addWidget(m_picture, 1);

    const auto changed = [this] {
        if (m_timer) {
            m_timer->start();
        }
    };
    auto* controls = new QHBoxLayout;
    const auto spin = [&](const QString& label, int minimum, int maximum, int value) {
        controls->addWidget(new QLabel(label, box));
        auto* spinBox = new QSpinBox(box);
        spinBox->setRange(minimum, maximum);
        spinBox->setValue(value);
        connect(spinBox, &QSpinBox::valueChanged, this, changed);
        controls->addWidget(spinBox);
        return spinBox;
    };
    m_players = spin(tr("Players"), 1, 4, 2);
    m_current = spin(tr("Up"), 1, 4, 1);
    m_ball = spin(tr("Ball"), 1, 9, 1);
    m_attract = new QCheckBox(tr("Game over"), box);
    m_attract->setToolTip(tr("As after a game: attract mode, no game running."));
    m_freePlay = new QCheckBox(tr("Free play"), box);
    m_freePlay->setChecked(true);
    for (QCheckBox* check : {m_attract, m_freePlay}) {
        connect(check, &QCheckBox::toggled, this, changed);
        controls->addWidget(check);
    }
    controls->addWidget(new QLabel(tr("Language"), box));
    m_language = new QComboBox(box);
    m_language->addItem(tr("As written"), QString());
    for (const std::string& language : m_facts.languages) {
        m_language->addItem(fromUtf8(language), fromUtf8(language));
    }
    connect(m_language, &QComboBox::currentIndexChanged, this, changed);
    controls->addWidget(m_language);
    controls->addStretch(1);
    auto* zoom = new ZoomBar(box);
    connect(zoom, &ZoomBar::zoomRequested, this, [this](double factor) {
        m_picture->setZoom(factor > 0 ? m_picture->zoom() * factor : 1.0);
    });
    connect(m_picture, &ZoomPicture::zoomChanged, zoom, &ZoomBar::setZoom);
    controls->addWidget(zoom);
    // Full screen, on the screen the window is on; with several, on the one chosen (the
    // backbox's).
    auto* fullScreen = new QToolButton(box);
    fullScreen->setObjectName(QStringLiteral("scoreboardFullScreenButton"));
    fullScreen->setText(tr("Full Screen"));
    fullScreen->setToolTip(tr("The preview over a whole screen, at its size. Escape or a click "
                              "closes it."));
    connect(fullScreen, &QToolButton::clicked, this, [this] { showFullScreen(screen()); });
    if (QGuiApplication::screens().size() > 1) {
        auto* menu = new QMenu(fullScreen);
        for (QScreen* each : QGuiApplication::screens()) {
            const QSize pixels = each->geometry().size() * each->devicePixelRatio();
            menu->addAction(tr("%1 (%2 × %3)")
                                .arg(each->name())
                                .arg(pixels.width())
                                .arg(pixels.height()),
                            this, [this, each] { showFullScreen(each); });
        }
        fullScreen->setMenu(menu);
        fullScreen->setPopupMode(QToolButton::MenuButtonPopup);
    }
    controls->addWidget(fullScreen);
    // The game's video modes, played with the keyboard in a window of ppuc's.
    auto* play = new QToolButton(box);
    play->setObjectName(QStringLiteral("playVideoModes"));
    play->setText(tr("Play Video Modes"));
    play->setToolTip(tr("Plays the variant's video modes in a window of ppuc's "
                        "(ppuc-video-play), on this scoreboard, with the keyboard: Shift or "
                        "the arrow keys for the flipper buttons, Space for launch, Up or L for "
                        "the lockbar."));
    connect(play, &QToolButton::clicked, this, &ScoreboardPage::playVideoModes);
    controls->addWidget(play);
    boxLayout->addLayout(controls);

    auto* calloutRow = new QHBoxLayout;
    calloutRow->addWidget(new QLabel(tr("Callout"), box));
    m_callout = new QLineEdit(box);
    m_callout->setPlaceholderText(tr("A callout over the scene, as the rules put one there"));
    connect(m_callout, &QLineEdit::textChanged, this, changed);
    calloutRow->addWidget(m_callout, 1);
    m_spot = new QComboBox(box);
    for (const std::string& spot : m_facts.spots) {
        m_spot->addItem(fromUtf8(spot));
    }
    m_spot->setEnabled(m_spot->count() > 0);
    connect(m_spot, &QComboBox::currentIndexChanged, this, changed);
    calloutRow->addWidget(m_spot);
    boxLayout->addLayout(calloutRow);

    m_status = new QLabel(box);
    m_status->setObjectName(QStringLiteral("scoreboardStatus"));
    m_status->setWordWrap(true);
    m_status->setEnabled(false);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    boxLayout->addWidget(m_status);
    layout->addWidget(box, 3);
}

void ScoreboardPage::createFacts(QVBoxLayout* layout)
{
    auto* row = new QHBoxLayout;

    // The values: what shows them, where they are set, and what the preview shows for them.
    auto* valuesBox = new QGroupBox(tr("Values the Rules Set"), this);
    auto* valuesLayout = new QVBoxLayout(valuesBox);
    m_values = new QTableWidget(static_cast<int>(m_facts.values.size()), 3, valuesBox);
    m_values->setObjectName(QStringLiteral("scoreboardValues"));
    m_values->setHorizontalHeaderLabels({tr("Value"), tr("Set by"), tr("Preview")});
    m_values->verticalHeader()->hide();
    m_values->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_values->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    int unset = 0;
    for (int row = 0; row < static_cast<int>(m_facts.values.size()); ++row) {
        const runtime::ScoreboardValue& value = m_facts.values[static_cast<std::size_t>(row)];
        auto* name = new QTableWidgetItem(fromUtf8(value.name));
        name->setFlags(name->flags() & ~Qt::ItemIsEditable);
        name->setToolTip(value.hides > 0
                             ? tr("Shown in %n field(s); hides %1 while it is not empty.", nullptr,
                                  value.shown)
                                   .arg(tr("%n field(s)", nullptr, value.hides))
                             : tr("Shown in %n field(s).", nullptr, value.shown));
        m_values->setItem(row, 0, name);
        QStringList by;
        for (const std::string& rule : value.setBy) {
            by << fromUtf8(rule);
        }
        if (value.byKit) {
            by << tr("the game kit");
        }
        auto* setBy = new QTableWidgetItem(
            by.isEmpty() ? tr("not found in the rules") : by.join(QStringLiteral(", ")));
        setBy->setFlags(setBy->flags() & ~Qt::ItemIsEditable);
        if (by.isEmpty()) {
            ++unset;
            setBy->setForeground(QColor(0xb0, 0x60, 0x00));
            setBy->setToolTip(tr("No rule of the game names it in kit.scoreboard.set(\"%1\", ...) "
                                 "or ppuc.scoreboardSet. A rule may still set it under a name it "
                                 "puts together; otherwise the field stays empty.")
                                  .arg(fromUtf8(value.name)));
        }
        m_values->setItem(row, 1, setBy);
        m_values->setItem(row, 2, new QTableWidgetItem(sampleFor(value.name)));
    }
    m_values->resizeColumnToContents(0);
    connect(m_values, &QTableWidget::cellChanged, this, [this](int, int column) {
        if (column == 2 && m_timer) {
            m_timer->start();
        }
    });
    valuesLayout->addWidget(m_values);
    if (unset > 0) {
        auto* note = new QLabel(
            tr("%n value(s) not found in the rules: set under a name put together at run time, "
               "or not at all.",
               nullptr, unset),
            valuesBox);
        note->setWordWrap(true);
        note->setEnabled(false);
        valuesLayout->addWidget(note);
    }
    row->addWidget(valuesBox, 3);

    auto* side = new QVBoxLayout;
    // The player's and the ball's variables, numbers for the preview.
    auto* variablesBox = new QGroupBox(tr("Player and Ball Variables"), this);
    auto* variablesLayout = new QVBoxLayout(variablesBox);
    const int count =
        static_cast<int>(m_facts.playerVariables.size() + m_facts.ballVariables.size());
    m_variables = new QTableWidget(count, 2, variablesBox);
    m_variables->setObjectName(QStringLiteral("scoreboardVariables"));
    m_variables->setHorizontalHeaderLabels({tr("Variable"), tr("Preview")});
    m_variables->verticalHeader()->hide();
    m_variables->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    int at = 0;
    const auto addVariable = [&](const QString& prefix, const std::string& name) {
        auto* item = new QTableWidgetItem(prefix + fromUtf8(name));
        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
        m_variables->setItem(at, 0, item);
        m_variables->setItem(at, 1, new QTableWidgetItem(QStringLiteral("1")));
        ++at;
    };
    for (const std::string& name : m_facts.playerVariables) {
        addVariable(QStringLiteral("player."), name);
    }
    for (const std::string& name : m_facts.ballVariables) {
        addVariable(QStringLiteral("ball."), name);
    }
    connect(m_variables, &QTableWidget::cellChanged, this, [this](int, int column) {
        if (column == 1 && m_timer) {
            m_timer->start();
        }
    });
    variablesLayout->addWidget(m_variables);
    side->addWidget(variablesBox, 1);

    // The files it names.
    auto* filesBox = new QGroupBox(tr("Files"), this);
    auto* filesLayout = new QVBoxLayout(filesBox);
    QStringList lines;
    for (const std::string& file : m_facts.files) {
        const bool missing = std::find(m_facts.missing.begin(), m_facts.missing.end(), file) !=
                             m_facts.missing.end();
        lines << (missing ? QStringLiteral("<span style=\"color:#b02020\">%1 – %2</span>")
                                .arg(fromUtf8(file).toHtmlEscaped(), tr("missing"))
                          : fromUtf8(file).toHtmlEscaped());
    }
    auto* files = new QLabel(
        tr("%1 × %2, %n field(s).", nullptr, m_facts.fields).arg(m_facts.width).arg(m_facts.height) +
            QStringLiteral("<br>") + lines.join(QStringLiteral("<br>")),
        filesBox);
    files->setObjectName(QStringLiteral("scoreboardFiles"));
    files->setWordWrap(true);
    filesLayout->addWidget(files);
    auto* buttons = new QHBoxLayout;
    auto* edit = new QPushButton(tr("Edit scoreboard.yaml..."), filesBox);
    edit->setObjectName(QStringLiteral("editScoreboard"));
    connect(edit, &QPushButton::clicked, this, &ScoreboardPage::editLayout);
    auto* media = new QPushButton(tr("Files..."), filesBox);
    media->setToolTip(tr("The game's files on its Media page: the frame, the pictures, the font."));
    connect(media, &QPushButton::clicked, this, &ScoreboardPage::mediaRequested);
    buttons->addWidget(edit);
    buttons->addWidget(media);
    buttons->addStretch(1);
    filesLayout->addLayout(buttons);
    side->addWidget(filesBox);
    row->addLayout(side, 2);
    layout->addLayout(row, 2);
}

QStringList ScoreboardPage::previewArguments() const
{
    QStringList arguments;
    if (m_drawSize.isValid()) {
        arguments << QStringLiteral("--size")
                  << QStringLiteral("%1x%2").arg(m_drawSize.width()).arg(m_drawSize.height());
    }
    arguments << QStringLiteral("--players") << QString::number(m_players->value());
    arguments << QStringLiteral("--current")
              << QString::number(std::min(m_current->value(), m_players->value()));
    arguments << QStringLiteral("--ball") << QString::number(m_ball->value());
    if (m_attract->isChecked()) {
        arguments << QStringLiteral("--attract");
    }
    if (m_freePlay->isChecked()) {
        arguments << QStringLiteral("--free-play");
    }
    if (const QString language = m_language->currentData().toString(); !language.isEmpty()) {
        arguments << QStringLiteral("--set") << QStringLiteral("language=") + language;
    }
    for (int row = 0; row < m_values->rowCount(); ++row) {
        const QString text = m_values->item(row, 2) ? m_values->item(row, 2)->text() : QString();
        if (!text.isEmpty()) {
            arguments << QStringLiteral("--set")
                      << m_values->item(row, 0)->text() + QLatin1Char('=') + text;
        }
    }
    for (int row = 0; row < m_variables->rowCount(); ++row) {
        const QString name = m_variables->item(row, 0)->text();
        const QString number = m_variables->item(row, 1) ? m_variables->item(row, 1)->text().trimmed()
                                                         : QString();
        if (number.isEmpty()) {
            continue;
        }
        const bool player = name.startsWith(QLatin1String("player."));
        arguments << (player ? QStringLiteral("--var") : QStringLiteral("--ball-var"))
                  << name.mid(name.indexOf(QLatin1Char('.')) + 1) + QLatin1Char('=') + number;
    }
    if (const QString callout = m_callout->text().trimmed(); !callout.isEmpty()) {
        arguments << QStringLiteral("--callout") << callout;
        if (m_spot->count() > 0) {
            arguments << QStringLiteral("--spot") << m_spot->currentText();
        }
    }
    return arguments;
}

std::string ScoreboardPage::layoutText() const
{
    const model::Game resolved = runtime::resolveVariant(*m_game, m_variantId);
    for (const model::Asset& asset : resolved.assets()) {
        if (asset.path == runtime::kScoreboardFile) {
            return project::readAsset(asset).value_or(std::string());
        }
    }
    return {};
}

bool ScoreboardPage::writePreviewFolder()
{
    if (m_folderWritten) {
        return true;
    }
    m_folder = std::make_unique<QTemporaryDir>();
    if (!m_folder->isValid()) {
        return false;
    }
    const std::filesystem::path root = io::pathFromUtf8(toUtf8(m_folder->path())) / "game";
    const model::Game resolved = runtime::resolveVariant(*m_game, m_variantId);
    for (const model::Asset& asset : resolved.assets()) {
        if (asset.path.rfind(runtime::kScoreboardFolder, 0) != 0) {
            continue;
        }
        const std::optional<std::string> bytes = project::readAsset(asset);
        const std::filesystem::path target = root / io::pathFromUtf8(asset.path);
        std::error_code code;
        std::filesystem::create_directories(target.parent_path(), code);
        if (!bytes || !io::writeTextFile(target, *bytes)) {
            return false;
        }
    }
    m_folderWritten = true;
    return true;
}

bool ScoreboardPage::isRendering() const
{
    return m_process && m_process->state() != QProcess::NotRunning;
}

void ScoreboardPage::playVideoModes()
{
    const QString program = findVideoPlay(loadRunSettings());
    if (program.isEmpty()) {
        m_status->setText(tr("ppuc-video-play, a program of ppuc, was not found beside "
                             "ppuc-pinmame (Settings, Run) or on the PATH."));
        return;
    }
    if (m_player && m_player->state() != QProcess::NotRunning) {
        m_status->setText(tr("The video modes are open already."));
        return;
    }
    // The variant as it is now, unsaved changes too, as its game folder.
    m_playFolder = std::make_unique<QTemporaryDir>();
    const std::filesystem::path folder = io::pathFromUtf8(toUtf8(m_playFolder->path())) / "game";
    const project::ExportResult exported = project::exportVariant(*m_game, m_variantId, folder);
    if (!exported.ok) {
        m_status->setText(tr("The variant cannot be written for ppuc-video-play: %1")
                              .arg(fromUtf8(exported.error)));
        return;
    }
    if (!m_player) {
        m_player = new QProcess(this);
        m_player->setObjectName(QStringLiteral("videoPlay"));
        m_player->setProcessChannelMode(QProcess::MergedChannels);
        connect(m_player, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
            const QStringList lines = QString::fromUtf8(m_player->readAll()).trimmed().split(QLatin1Char('\n'));
            // Its last line says how the last mode ended, or why nothing played.
            m_status->setText(code == 0 ? tr("Video modes closed. %1").arg(lines.value(lines.size() - 1))
                                        : tr("ppuc-video-play: %1").arg(lines.join(QLatin1Char(' '))));
        });
    }
    m_status->setText(tr("Video modes open in their own window."));
    m_player->start(program, {QDir(m_playFolder->path()).filePath(QStringLiteral("game"))});
}

bool ScoreboardPage::renderPreview()
{
    if (!m_facts.present || !m_facts.error.empty()) {
        m_picture->setEmptyText(tr("No preview: the layout cannot be read."));
        return false;
    }
    const QString program = findScoreboardPreview(loadRunSettings());
    if (program.isEmpty() || !QFileInfo(program).isExecutable()) {
        m_picture->setEmptyText(
            tr("No preview: ppuc-scoreboard-preview, a program of ppuc, was not found beside "
               "ppuc-pinmame (Settings, Run) or on the PATH."));
        return false;
    }
    if (isRendering()) {
        m_again = true;
        return true;
    }
    if (!writePreviewFolder()) {
        m_status->setText(tr("The scoreboard's files cannot be written for the preview."));
        return false;
    }
    const QString png = QDir(m_folder->path()).filePath(QStringLiteral("preview.png"));
    QStringList arguments = {QDir(m_folder->path()).filePath(QStringLiteral("game")), png};
    arguments << previewArguments();
    if (!m_process) {
        m_process = new QProcess(this);
        m_process->setProcessChannelMode(QProcess::MergedChannels);
        connect(m_process, &QProcess::finished, this, [this, png](int code, QProcess::ExitStatus) {
            const QString output = QString::fromUtf8(m_process->readAll()).trimmed();
            if (code == 0) {
                m_picture->setPicture(QPixmap(png));
                if (m_fullScreen) {
                    static_cast<FullScreenPreview*>(m_fullScreen.data())
                        ->setPicture(m_picture->picture());
                }
                // Its first line says how long it took ("wrote <png> (1920x1080), 1531 glyphs
                // prepared in ..."), without the file's place; the rest is for a PUP pack.
                QString first = output.section(QLatin1Char('\n'), 0, 0);
                if (const qsizetype open = first.indexOf(QLatin1String(" ("));
                    first.startsWith(QLatin1String("wrote ")) && open > 0) {
                    first = first.mid(open + 2).replace(QLatin1String("), "),
                                                        QLatin1String(", "));
                }
                m_status->setText(first);
            } else {
                m_picture->setPicture(QPixmap());
                m_picture->setEmptyText(tr("ppuc-scoreboard-preview failed."));
                m_status->setText(output);
            }
            if (m_again) {
                m_again = false;
                renderPreview();
            }
        });
    }
    m_process->start(program, arguments);
    return true;
}

bool ScoreboardPage::applyLayout(const QString& text, QString* error)
{
    const std::string bytes = toUtf8(text);
    const io::YamlParseResult parsed = io::parseYaml(bytes);
    if (!parsed.error.empty()) {
        if (error) {
            *error = fromUtf8(parsed.error);
        }
        return false;
    }
    model::Asset asset;
    asset.bytes = std::make_shared<const std::string>(bytes);
    const std::string path =
        runtime::variantFilesPrefix(m_variantId) + runtime::kScoreboardFile;
    if (m_handler) {
        m_handler(edit::setAsset(*m_game, path, std::move(asset)));
    }
    return true;
}

void ScoreboardPage::editLayout()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("scoreboard.yaml"));
    dialog.setObjectName(QStringLiteral("scoreboardYaml"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* note = new QLabel(tr("What goes where on the scoreboard: ppuc's HANDBOOK, \"The "
                               "scoreboard\". Apply changes the project (undo takes it back) "
                               "and draws it again."),
                            &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* editor = new QPlainTextEdit(fromUtf8(layoutText()), &dialog);
    editor->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    editor->setLineWrapMode(QPlainTextEdit::NoWrap);
    layout->addWidget(editor, 1);
    auto* buttons =
        new QDialogButtonBox(QDialogButtonBox::Apply | QDialogButtonBox::Cancel, &dialog);
    connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, &dialog,
            [this, editor, &dialog] {
                QString error;
                if (applyLayout(editor->toPlainText(), &error)) {
                    dialog.accept();
                } else {
                    QMessageBox::warning(&dialog, tr("Not Applied"),
                                         tr("This is no YAML: %1").arg(error));
                }
            });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.resize(900, 760);
    dialog.exec();
}

} // namespace ppucconfig::app
