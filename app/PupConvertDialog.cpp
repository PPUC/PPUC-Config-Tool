#include "PupConvertDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QScreen>
#include <QScrollArea>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QThread>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <initializer_list>

#include "Run.h"
#include "Translations.h"
#include "io/Utf8Path.h"
#include "project/ProjectFile.h"
#include "runtime/PupOverlay.h"

namespace ppucconfig::app {

namespace {

struct Preset {
    int width;
    int height;
};

// Monitors backboxes have: 16:9 for a backglass or a FullDMD, 4:3 and 5:4 for older
// backglasses, the wide strips toppers and DMD screens are.
const Preset kPresets[] = {{1920, 1080}, {1280, 720},  {1366, 768}, {1280, 1024},
                           {1024, 768},  {1920, 540},  {1920, 480}, {1280, 390}};

std::filesystem::path pathOf(const QString& text)
{
    return io::pathFromUtf8(text.trimmed().toStdString());
}

QString windowLabel(runtime::PupWindow window)
{
    switch (window) {
    case runtime::PupWindow::ScoreView:
        return PupConvertDialog::tr("Score view (FullDMD)");
    case runtime::PupWindow::Topper:
        return PupConvertDialog::tr("Topper");
    case runtime::PupWindow::Backglass:
        break;
    }
    return PupConvertDialog::tr("Backglass");
}

QString windowList(const std::vector<runtime::PupWindow>& windows)
{
    QStringList names;
    for (const runtime::PupWindow window : windows) {
        names << windowLabel(window);
    }
    return names.isEmpty() ? PupConvertDialog::tr("no window")
                           : names.join(QStringLiteral(", "));
}

// The columns of the list of videos.
enum VideoColumn { VideoFile, VideoSource, VideoResult, VideoScreens, VideoState, VideoColumns };
constexpr int kVideoPlanned = Qt::UserRole;

QString videoText(const std::string& format, std::uintmax_t bytes)
{
    QString text = QString::fromStdString(format).replace(QLatin1Char('x'), QStringLiteral(" x "));
    if (bytes > 0) {
        text += text.isEmpty() ? QString() : QStringLiteral(", ");
        text += QLocale().formattedDataSize(static_cast<qint64>(bytes), 1,
                                            QLocale::DataSizeTraditionalFormat);
    }
    return text;
}

// What an entry of an overlay box stands for.
enum class OverlayEntry { Pack, None, File, Choose };
constexpr int kOverlayEntry = Qt::UserRole;
constexpr int kOverlayFile = Qt::UserRole + 1;
// The width an overlay is kept at for the preview.
constexpr int kOverlayPreviewWidth = 640;

// A PNG's bytes, nothing when the file cannot be read.
std::optional<std::string> readBytes(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    return file.readAll().toStdString();
}

// How much of the rectangle (in pixels of a window of that size) the overlay hides, in percent:
// it is stretched over the whole window.
int hiddenPercent(const QImage& overlay, const runtime::PupScreenPlacement& placement,
                  const runtime::PupMonitor& monitor)
{
    if (overlay.isNull() || monitor.width <= 0 || monitor.height <= 0) {
        return 0;
    }
    const double scaleX = static_cast<double>(overlay.width()) / monitor.width;
    const double scaleY = static_cast<double>(overlay.height()) / monitor.height;
    const QRect box = QRect(QPoint(static_cast<int>(placement.x * scaleX),
                                   static_cast<int>(placement.y * scaleY)),
                            QSize(static_cast<int>(placement.width * scaleX),
                                  static_cast<int>(placement.height * scaleY)))
                          .intersected(overlay.rect());
    if (box.isEmpty()) {
        return 0;
    }
    qint64 alpha = 0;
    for (int y = box.top(); y <= box.bottom(); ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(overlay.constScanLine(y));
        for (int x = box.left(); x <= box.right(); ++x) {
            alpha += qAlpha(line[x]);
        }
    }
    return static_cast<int>(alpha * 100 / (255LL * box.width() * box.height()));
}

} // namespace

// The windows the machine shows side by side, each with the screens the pack places in it: what
// a layout option and full screen do, before anything is converted.
class PupLayoutPreview final : public QWidget {
public:
    explicit PupLayoutPreview(QWidget* parent)
        : QWidget(parent)
    {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    [[nodiscard]] QSize sizeHint() const override { return {480, 220}; }
    [[nodiscard]] QSize minimumSizeHint() const override { return {240, 220}; }

    void show(const runtime::PupLayout& layout,
              std::vector<runtime::PupScreenPlacement> placements,
              std::map<runtime::PupWindow, QImage> overlays = {})
    {
        m_overlays = std::move(overlays);
        m_layout = layout;
        m_placements = std::move(placements);
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        std::vector<runtime::PupWindow> shown;
        double totalWidth = 0;
        for (const runtime::PupWindow window : runtime::pupWindows()) {
            const runtime::PupMonitor& monitor = m_layout.monitor(window);
            if (monitor.shown && monitor.width > 0 && monitor.height > 0) {
                shown.push_back(window);
                totalWidth += static_cast<double>(monitor.width) / monitor.height;
            }
        }
        if (shown.empty()) {
            return;
        }
        const double gap = 12;
        const double labelHeight = fontMetrics().height() + 4;
        const double available = width() - gap * static_cast<double>(shown.size() - 1);
        const double high = std::min(height() - labelHeight, available / totalWidth);
        double left = 0;
        const QPalette colours = palette();
        for (const runtime::PupWindow window : shown) {
            const runtime::PupMonitor& monitor = m_layout.monitor(window);
            const double scale = high / monitor.height;
            const QRectF frame(left, labelHeight, monitor.width * scale, high);
            painter.setPen(colours.color(QPalette::WindowText));
            painter.drawText(QRectF(left, 0, frame.width(), labelHeight),
                             Qt::AlignLeft | Qt::AlignVCenter, windowLabel(window));
            painter.fillRect(frame, QColor(20, 20, 20));
            const auto boxOf = [&](const runtime::PupScreenPlacement& placement) {
                return QRectF(frame.left() + placement.x * scale,
                              frame.top() + placement.y * scale, placement.width * scale,
                              placement.height * scale);
            };
            bool root = true;
            for (const runtime::PupScreenPlacement& placement : m_placements) {
                if (placement.window != window) {
                    continue;
                }
                QColor fill = root ? QColor(70, 70, 70)
                                   : (placement.fullscreen ? QColor(40, 120, 200, 170)
                                                           : QColor(220, 140, 40, 170));
                painter.fillRect(boxOf(placement), fill);
                root = false;
            }
            // PUP lays the overlay over everything in the window; only the names stay readable.
            if (const auto overlay = m_overlays.find(window);
                overlay != m_overlays.end() && !overlay->second.isNull()) {
                painter.setRenderHint(QPainter::SmoothPixmapTransform);
                painter.drawImage(frame, overlay->second);
            }
            std::vector<std::pair<QRectF, QString>> labels;
            for (const runtime::PupScreenPlacement& placement : m_placements) {
                if (placement.window != window) {
                    continue;
                }
                const QRectF box = boxOf(placement);
                painter.setPen(QColor(230, 230, 230));
                painter.drawRect(box.adjusted(0.5, 0.5, -0.5, -0.5));
                // The number and the pack's name for the screen: a box at the bottom of a
                // backglass is a topper or a DMD only by its name.
                QString label = QString::fromStdString(placement.screen);
                if (!placement.description.empty()) {
                    label += QLatin1Char(' ') + QString::fromStdString(placement.description);
                }
                // Screens at the same place share a line. The window's own screen has none where
                // another one starts in its corner.
                const auto there = std::find_if(labels.begin(), labels.end(), [&](const auto& at) {
                    return (at.first.topLeft() - box.topLeft()).manhattanLength() < labelHeight;
                });
                if (there == labels.end()) {
                    labels.emplace_back(box, label);
                } else if (there == labels.begin()) {
                    *there = {box, label};
                } else {
                    there->second += QStringLiteral(", ") + label;
                }
            }
            for (const auto& [box, label] : labels) {
                painter.save();
                painter.setClipRect(box);
                painter.drawText(box.adjusted(3, 1, -2, -1), Qt::AlignLeft | Qt::AlignTop, label);
                painter.restore();
            }
            left += frame.width() + gap;
        }
    }

private:
    runtime::PupLayout m_layout;
    std::vector<runtime::PupScreenPlacement> m_placements;
    std::map<runtime::PupWindow, QImage> m_overlays;
};

PupConvertDialog::PupConvertDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Convert PUP Pack for a Machine"));
    setObjectName(QStringLiteral("pupConvertDialog"));

    auto* intro = new QLabel(
        tr("Converts a PUP pack so that the machine's Raspberry Pi plays every video in "
           "hardware, at exactly the size it is shown at. The pack can be the zip as it is "
           "downloaded: its layout options are offered here, its Windows batch files are read, "
           "never run. Choose which of PUP's windows the machine shows: what it does not show "
           "is left out and not converted."),
        this);
    intro->setWordWrap(true);

    auto* form = new QFormLayout;
    // Fields take the width there is, on macOS too (its style keeps them at their size).
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_source = new QLineEdit(this);
    m_source->setToolTip(tr("The pack's folder (with screens.pup, playlists.pup and "
                            "triggers.pup), the folder a download was unpacked into, or the "
                            "downloaded zip."));
    auto* chooseFolder = new QPushButton(tr("Folder..."), this);
    auto* chooseZip = new QPushButton(tr("Zip..."), this);
    connect(chooseFolder, &QPushButton::clicked, this, [this] {
        const QString folder =
            QFileDialog::getExistingDirectory(this, tr("Choose the PUP Pack"), m_source->text());
        if (!folder.isEmpty()) {
            m_source->setText(folder);
        }
    });
    connect(chooseZip, &QPushButton::clicked, this, [this] {
        const QString zip = QFileDialog::getOpenFileName(
            this, tr("Choose the Downloaded PUP Pack"), m_source->text(),
            tr("Zip archives (*.zip)"));
        if (!zip.isEmpty()) {
            m_source->setText(zip);
        }
    });
    auto* sourceLine = new QHBoxLayout;
    sourceLine->addWidget(m_source, 1);
    sourceLine->addWidget(chooseFolder);
    sourceLine->addWidget(chooseZip);

    m_found = new QLabel(this);
    m_found->setWordWrap(true);
    m_found->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_readme = new QPushButton(tr("Readme..."), this);
    m_readme->setToolTip(tr("The pack's readme. Its Windows steps (dmddevice files, PinUP "
                            "folders, batch files) are not needed: this dialog does them."));
    connect(m_readme, &QPushButton::clicked, this, &PupConvertDialog::showReadme);
    // What was found, on a line of its own below the pack: a word-wrapped label in a form row
    // does not get the height its lines need.
    m_found->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    auto* found = new QWidget(this);
    auto* foundLine = new QHBoxLayout(found);
    foundLine->setContentsMargins(0, 0, 0, 0);
    foundLine->addWidget(m_found, 1);
    foundLine->addWidget(m_readme, 0, Qt::AlignTop);
    form->addRow(tr("PUP pack"), sourceLine);
    form->addRow(found);

    m_option = new QComboBox(this);
    m_option->setToolTip(tr("The pack's layout options: each places the screens differently. "
                            "The picture below shows the one chosen on the machine's windows."));
    m_optionLabel = new QLabel(tr("Layout option"), this);
    form->addRow(m_optionLabel, m_option);

    m_name = new QLineEdit(this);
    m_name->setToolTip(
        tr("The name ppuc-dmd finds the pack by: the ROM name it runs with, which is [Game] Rom "
           "in ppuc-dmd.ini or the name of the folder of the Serum colorization (.cROMc). A "
           "downloaded pack is often named after another ROM (a Pinball Arcade one, say)."));
    form->addRow(tr("Name (ROM)"), m_name);

    m_target = new QLineEdit(this);
    m_target->setToolTip(tr("A folder of its own for the converted pack, named like the pack, for "
                            "pupvideos/<name> on the machine. Converting into it again converts "
                            "only what changed."));
    auto* browseTarget = new QPushButton(tr("Choose..."), this);
    connect(browseTarget, &QPushButton::clicked, this, [this] {
        QString folder = QFileDialog::getExistingDirectory(
            this, tr("Choose Where the Converted Pack Goes"), m_target->text());
        if (folder.isEmpty()) {
            return;
        }
        // A folder chosen to hold packs (pupvideos) gets one named after the pack.
        const QString name = m_name->text().trimmed();
        if (!name.isEmpty() && QFileInfo(folder).fileName() != name &&
            !QFile::exists(QDir(folder).filePath(QString::fromUtf8(runtime::kPupScreensIni)))) {
            folder = QDir(folder).filePath(name);
        }
        m_target->setText(folder);
    });
    auto* targetLine = new QHBoxLayout;
    targetLine->addWidget(m_target, 1);
    targetLine->addWidget(browseTarget);
    form->addRow(tr("Converted pack"), targetLine);

    m_codec = new QComboBox(this);
    m_codec->setObjectName(QStringLiteral("pupCodec"));
    m_codec->addItem(tr("Raspberry Pi 4 or 5 (HEVC)"), static_cast<int>(runtime::PupCodec::Hevc));
    m_codec->addItem(tr("Raspberry Pi 3 or Zero 2 W (H.264)"),
                     static_cast<int>(runtime::PupCodec::H264));
    m_codec->setToolTip(
        tr("The Pi the pack will run on. Each decodes another codec in hardware: a Pi 5 only "
           "HEVC, a Pi 3 and a Zero 2 W only H.264, there up to 1920 x 1080. A pack converted "
           "for the other one plays in software, which stutters."));
    form->addRow(tr("Machine's Pi"), m_codec);
    connect(m_codec, &QComboBox::currentIndexChanged, this, [this] { updatePlan(); });

    auto* windows = new QGroupBox(tr("Windows of the machine"), this);
    auto* grid = new QGridLayout(windows);
    for (const runtime::PupWindow window : runtime::pupWindows()) {
        const int index = static_cast<int>(window);
        WindowRow& line = m_rows[index];
        line.shown = new QCheckBox(windowLabel(window), windows);
        line.preset = new QComboBox(windows);
        for (const Preset& preset : kPresets) {
            line.preset->addItem(QStringLiteral("%1 x %2").arg(preset.width).arg(preset.height),
                                 QSize(preset.width, preset.height));
        }
        line.preset->addItem(tr("Other size"), QSize());
        line.width = new QSpinBox(windows);
        line.height = new QSpinBox(windows);
        for (QSpinBox* box : {line.width, line.height}) {
            box->setRange(16, 4096);
            box->setSingleStep(2);
        }
        line.width->setValue(1920);
        line.height->setValue(1080);
        line.width->setToolTip(tr("Width of the monitor in pixels"));
        line.height->setToolTip(tr("Height of the monitor in pixels"));
        grid->addWidget(line.shown, index, 0);
        grid->addWidget(line.preset, index, 1);
        grid->addWidget(line.width, index, 2);
        grid->addWidget(new QLabel(QStringLiteral("x"), windows), index, 3);
        grid->addWidget(line.height, index, 4);
        line.overlay = new QComboBox(windows);
        line.overlay->setObjectName(QStringLiteral("pupOverlay%1").arg(index));
        line.overlay->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        line.overlay->setMinimumContentsLength(16);
        line.overlay->setToolTip(
            tr("The picture PUP lays over the whole window, with holes where the videos show. "
               "Packs often bring several: the picture below shows the one chosen. A picture of "
               "your own is a PNG with transparent places, best in the window's size."));
        grid->addWidget(line.overlay, index, 5);
        connect(line.overlay, &QComboBox::activated, this, [this, &line, window](int entry) {
            if (static_cast<OverlayEntry>(line.overlay->itemData(entry, kOverlayEntry).toInt()) ==
                OverlayEntry::Choose) {
                line.overlay->setCurrentIndex(line.overlayBefore);
                chooseOwnOverlay(window);
                return;
            }
            line.overlayBefore = entry;
            updatePlan();
        });

        connect(line.preset, &QComboBox::activated, this, [&line] {
            const QSize size = line.preset->currentData().toSize();
            if (size.isValid()) {
                line.width->setValue(size.width());
                line.height->setValue(size.height());
            }
        });
        auto sizeChanged = [this, &line] {
            const int found = line.preset->findData(QSize(line.width->value(),
                                                          line.height->value()));
            line.preset->setCurrentIndex(found >= 0 ? found : line.preset->count() - 1);
            updatePlan();
        };
        connect(line.width, &QSpinBox::valueChanged, this, sizeChanged);
        connect(line.height, &QSpinBox::valueChanged, this, sizeChanged);
        connect(line.shown, &QCheckBox::toggled, this, [this, &line](bool on) {
            line.preset->setEnabled(on);
            line.width->setEnabled(on);
            line.height->setEnabled(on);
            line.overlay->setEnabled(on);
            updatePlan();
        });
        line.shown->setChecked(window == runtime::PupWindow::Backglass);
        line.shown->toggled(line.shown->isChecked());
    }
    m_rows[static_cast<int>(runtime::PupWindow::Backglass)].shown->setToolTip(
        tr("PUP's screen 2 (or 6), with every screen placed in it"));
    m_rows[static_cast<int>(runtime::PupWindow::ScoreView)].shown->setToolTip(
        tr("PUP's screen 5 (or 1), the FullDMD, with every screen placed in it"));
    m_rows[static_cast<int>(runtime::PupWindow::Topper)].shown->setToolTip(
        tr("PUP's screen 0, with every screen placed in it"));

    grid->setColumnStretch(5, 1);
    const int below = static_cast<int>(runtime::pupWindows().size());
    m_fullscreen = new QCheckBox(tr("Main videos full screen, without the pack's frame"), windows);
    m_fullscreen->setToolTip(
        tr("Many packs draw a frame around their videos, with small screens in it. A backbox "
           "often has a frame of its own around a monitor smaller than the backglass: then the "
           "main videos can fill the window. The frame's small screens are left out."));
    m_fit = new QComboBox(windows);
    m_fit->addItem(tr("Fill, cut at the edges"), static_cast<int>(runtime::PupFit::Fill));
    m_fit->addItem(tr("Fit, black bars"), static_cast<int>(runtime::PupFit::Fit));
    m_fit->setToolTip(tr("The window has another shape than the place the pack made the videos "
                         "for: fill it and cut what sticks out, or show the whole video with "
                         "black bars."));
    m_fit->setEnabled(false);
    grid->addWidget(m_fullscreen, below, 0, 1, 2);
    grid->addWidget(m_fit, below, 2, 1, 3);
    connect(m_fullscreen, &QCheckBox::toggled, this, [this](bool on) {
        m_fit->setEnabled(on);
        updatePlan();
    });
    connect(m_fit, &QComboBox::currentIndexChanged, this, [this] { updatePlan(); });

    m_triggers = new QComboBox(this);
    m_triggers->addItem(tr("Automatic: the colorization's if it has any, else the pack's"),
                        QStringLiteral("auto"));
    m_triggers->addItem(tr("The pack's DMD images (PuPCapture)"), QStringLiteral("pack"));
    m_triggers->addItem(tr("The Serum colorization's PUP triggers"), QStringLiteral("serum"));
    m_triggers->setToolTip(
        tr("Who fires the pack's DMD triggers on a PPUC/DMD machine. A Serum colorization "
           "with PUP triggers was made for one pack: for another pack choose the pack's own "
           "images, which ppuc-dmd then matches against the DMD while Serum only colorizes."));
    auto* triggerForm = new QFormLayout;
    // Fields take the width there is, on macOS too (its style keeps them at their size).
    triggerForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    triggerForm->addRow(tr("DMD triggers"), m_triggers);
    connect(m_triggers, &QComboBox::currentIndexChanged, this, [this] { updatePlan(); });

    m_sound = new QCheckBox(tr("Play the pack's sound"), this);
    m_sound->setChecked(true);
    m_sound->setToolTip(
        tr("Off: the machine shows the pack's videos silent and does not even decode their "
           "sound, for packs whose sound the machine does not need. The converted pack keeps "
           "its sound, so it can be switched on again in ppuc-dmd.ini."));
    triggerForm->addRow(tr("Sound"), m_sound);

    m_preview = new PupLayoutPreview(this);
    auto* legend = new QLabel(
        tr("Grey: the window's own screen, the pack's background or frame. Where no other "
           "screen lies on it, an option \"DMD on BG\" leaves room for the DMD a PC shows there; "
           "on a machine with a real DMD it stays background. Orange: a screen the pack places "
           "in the window, with its number and name from screens.pup. Blue: a main video full "
           "screen. Over them lies the overlay, the frame of the pack or your own."),
        this);
    legend->setWordWrap(true);
    legend->setObjectName(QStringLiteral("pupPreviewLegend"));
    m_plan = new QLabel(this);
    m_plan->setWordWrap(true);
    m_plan->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_videos = new QTreeWidget(this);
    m_videos->setObjectName(QStringLiteral("pupVideos"));
    m_videos->setColumnCount(VideoColumns);
    m_videos->setHeaderLabels({tr("Video"), tr("Original"), tr("Converted"), tr("Screens"),
                               tr("State")});
    m_videos->setRootIsDecorated(false);
    m_videos->setUniformRowHeights(true);
    m_videos->setAlternatingRowColors(true);
    m_videos->header()->setStretchLastSection(true);
    m_videos->setColumnWidth(VideoFile, 220);
    m_videos->setColumnWidth(VideoSource, 165);
    m_videos->setColumnWidth(VideoResult, 165);
    m_videos->setColumnWidth(VideoScreens, 65);
    m_progress = new QProgressBar(this);
    m_progress->setVisible(false);
    m_log = new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setVisible(false);

    auto* buttons = new QDialogButtonBox(this);
    m_convert = buttons->addButton(tr("Convert"), QDialogButtonBox::AcceptRole);
    m_close = buttons->addButton(QDialogButtonBox::Close);
    connect(m_convert, &QPushButton::clicked, this, &PupConvertDialog::convert);
    connect(m_close, &QPushButton::clicked, this, &PupConvertDialog::reject);

    connect(m_source, &QLineEdit::textChanged, this, [this] {
        readSource();
        updatePlan();
    });
    connect(m_option, &QComboBox::currentIndexChanged, this, [this] {
        fillOverlays();
        updatePlan();
    });
    connect(m_name, &QLineEdit::textChanged, this, [this](const QString& name) {
        // A target named after the pack follows its name.
        const QString target = m_target->text().trimmed();
        if (!m_nameShown.isEmpty() && !target.isEmpty() &&
            QFileInfo(target).fileName() == m_nameShown && !name.trimmed().isEmpty()) {
            m_target->setText(QFileInfo(target).dir().filePath(name.trimmed()));
        }
        m_nameShown = name.trimmed();
        updatePlan();
    });
    connect(m_target, &QLineEdit::textChanged, this, [this](const QString& folder) {
        // A pack converted before says how: its windows again.
        QFile ini(QDir(folder.trimmed()).filePath(QString::fromUtf8(runtime::kPupScreensIni)));
        if (ini.open(QIODevice::ReadOnly)) {
            if (const std::optional<runtime::PupLayout> layout =
                    runtime::parsePupScreensIni(ini.readAll().toStdString())) {
                setPupLayout(*layout);
                restoreOverlays();
            }
        }
        updatePlan();
    });

    // The choices and the plan scroll: a pack's notes, options and screens can take more than a
    // screen's height. The progress, the log and the buttons stay below, always reachable.
    auto* content = new QWidget;
    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->addWidget(intro);
    contentLayout->addLayout(form);
    contentLayout->addWidget(windows);
    contentLayout->addLayout(triggerForm);
    contentLayout->addWidget(m_preview);
    contentLayout->addWidget(legend);
    contentLayout->addWidget(m_plan);
    contentLayout->addStretch(1);
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(content);
    m_log->setMaximumHeight(180);

    auto* layout = new QVBoxLayout(this);
    m_tabs = new QTabWidget(this);
    m_tabs->setDocumentMode(true);
    m_tabs->addTab(scroll, tr("Pack and Machine"));
    m_tabs->addTab(m_videos, tr("Videos"));
    layout->addWidget(m_tabs, 1);
    layout->addWidget(m_progress);
    layout->addWidget(m_log);
    layout->addWidget(buttons);
    // As tall as the content wants, at most what the screen has room for.
    int height = content->sizeHint().height() + buttons->sizeHint().height() +
                 m_tabs->tabBar()->sizeHint().height() + 40;
    if (const QScreen* screen = parentWidget() ? parentWidget()->screen() : this->screen()) {
        height = std::min(height, screen->availableGeometry().height() - 60);
    }
    resize(760, height);
    readSource();
    updatePlan();
}

PupConvertDialog::~PupConvertDialog()
{
    if (m_thread) {
        m_cancel = true;
        m_thread->wait();
    }
}

PupConvertDialog::WindowRow& PupConvertDialog::row(runtime::PupWindow window)
{
    return m_rows[static_cast<int>(window)];
}

void PupConvertDialog::setSource(const QString& folderOrZip)
{
    m_source->setText(folderOrZip);
}

void PupConvertDialog::setTarget(const QString& folder)
{
    m_target->setText(folder);
}

void PupConvertDialog::setPupLayout(const runtime::PupLayout& layout)
{
    m_codec->setCurrentIndex(std::max(0, m_codec->findData(static_cast<int>(layout.codec))));
    for (const runtime::PupWindow window : runtime::pupWindows()) {
        const runtime::PupMonitor& monitor = layout.monitor(window);
        WindowRow& line = row(window);
        if (monitor.width > 0 && monitor.height > 0) {
            line.width->setValue(monitor.width);
            line.height->setValue(monitor.height);
        }
        line.shown->setChecked(monitor.shown);
        setOverlay(window, monitor.overlay);
    }
}

runtime::PupLayout PupConvertDialog::windowsLayout() const
{
    runtime::PupLayout layout;
    layout.codec = static_cast<runtime::PupCodec>(m_codec->currentData().toInt());
    for (const runtime::PupWindow window : runtime::pupWindows()) {
        const WindowRow& line = m_rows[static_cast<int>(window)];
        runtime::PupMonitor& monitor = layout.monitor(window);
        monitor.shown = line.shown->isChecked();
        monitor.width = line.width->value();
        monitor.height = line.height->value();
        switch (static_cast<OverlayEntry>(line.overlay->currentData(kOverlayEntry).toInt())) {
        case OverlayEntry::None:
            monitor.overlay = std::string();
            break;
        case OverlayEntry::File:
            monitor.overlay = line.overlay->currentData(kOverlayFile).toString().toStdString();
            break;
        case OverlayEntry::Pack:
        case OverlayEntry::Choose:
            break;
        }
    }
    return layout;
}

runtime::PupLayout PupConvertDialog::pupLayout() const
{
    runtime::PupLayout layout = windowsLayout();
    if (!m_fullscreen || !m_fullscreen->isChecked() || !m_pack || !m_pack->usable()) {
        return layout;
    }
    layout.fullscreenFit = static_cast<runtime::PupFit>(m_fit->currentData().toInt());
    const runtime::PupPack pack = runtime::readPupPack(packAssets(), "pack/");
    for (const runtime::PupWindow window : runtime::pupWindows()) {
        if (layout.monitor(window).shown) {
            for (const std::string& screen : runtime::pupMainScreens(pack, layout, window)) {
                layout.fullscreen.insert(screen);
            }
        }
    }
    return layout;
}

QString PupConvertDialog::sourceText() const
{
    return m_found->text();
}

QString PupConvertDialog::planText() const
{
    return m_plan->text();
}

QStringList PupConvertDialog::optionNames() const
{
    QStringList names;
    for (int i = 0; i < m_option->count(); ++i) {
        names << m_option->itemText(i);
    }
    return names;
}

void PupConvertDialog::setOption(int index)
{
    m_option->setCurrentIndex(index);
}

void PupConvertDialog::setFullscreen(bool on, runtime::PupFit fit)
{
    m_fit->setCurrentIndex(std::max(0, m_fit->findData(static_cast<int>(fit))));
    m_fullscreen->setChecked(on);
}

QString PupConvertDialog::packName() const
{
    return m_name->text().trimmed();
}

const runtime::PupPackOption* PupConvertDialog::option() const
{
    if (!m_pack || m_pack->options.empty()) {
        return nullptr;
    }
    const int index = m_option->currentIndex();
    return index >= 0 && index < static_cast<int>(m_pack->options.size())
               ? &m_pack->options[static_cast<std::size_t>(index)]
               : nullptr;
}

std::vector<model::Asset> PupConvertDialog::sourceAssets() const
{
    if (!m_pack || !m_pack->usable()) {
        return {};
    }
    return runtime::pupPackAssets(*m_pack, option(), "pack");
}

std::vector<model::Asset> PupConvertDialog::packAssets() const
{
    std::vector<model::Asset> assets = sourceAssets();
    // Of the user's own pictures only those chosen.
    const runtime::PupLayout layout = windowsLayout();
    for (const OwnOverlay& own : m_ownOverlays) {
        const bool chosen = std::any_of(
            runtime::pupWindows().begin(), runtime::pupWindows().end(),
            [&](runtime::PupWindow window) {
                return layout.monitor(window).shown && layout.monitor(window).overlay == own.file;
            });
        if (chosen) {
            model::Asset asset;
            asset.path = "pack/" + own.file;
            asset.bytes = own.bytes;
            assets.push_back(std::move(asset));
        }
    }
    return assets;
}

void PupConvertDialog::fillOverlays()
{
    const runtime::PupPack pack = runtime::readPupPack(sourceAssets(), "pack/");
    const std::vector<std::string> images = runtime::pupOverlayImages(pack);
    for (const runtime::PupWindow window : runtime::pupWindows()) {
        WindowRow& line = row(window);
        const std::optional<std::string> before = windowsLayout().monitor(window).overlay;
        line.overlay->clear();
        const auto add = [&](const QString& text, OverlayEntry entry, const std::string& file) {
            line.overlay->addItem(text);
            const int at = line.overlay->count() - 1;
            line.overlay->setItemData(at, static_cast<int>(entry), kOverlayEntry);
            line.overlay->setItemData(at, QString::fromStdString(file), kOverlayFile);
        };
        // The text of the first one says what the pack does; updatePlan() sets it.
        add(QString(), OverlayEntry::Pack, {});
        add(tr("No overlay"), OverlayEntry::None, {});
        for (const std::string& file : images) {
            add(QFileInfo(QString::fromStdString(file)).fileName(), OverlayEntry::File, file);
        }
        for (const OwnOverlay& own : m_ownOverlays) {
            add(tr("%1 (own)").arg(QFileInfo(QString::fromStdString(own.file)).fileName()),
                OverlayEntry::File, own.file);
        }
        add(tr("Own picture..."), OverlayEntry::Choose, {});
        setOverlay(window, before);
    }
}

QStringList PupConvertDialog::overlayNames(runtime::PupWindow window) const
{
    const QComboBox* box = m_rows[static_cast<int>(window)].overlay;
    QStringList names;
    for (int i = 0; i < box->count(); ++i) {
        names << box->itemText(i);
    }
    return names;
}

void PupConvertDialog::setOverlay(runtime::PupWindow window,
                                  const std::optional<std::string>& file)
{
    WindowRow& line = row(window);
    int entry = 0;
    for (int i = 0; file && i < line.overlay->count(); ++i) {
        const auto kind =
            static_cast<OverlayEntry>(line.overlay->itemData(i, kOverlayEntry).toInt());
        if ((file->empty() && kind == OverlayEntry::None) ||
            (!file->empty() && kind == OverlayEntry::File &&
             runtime::sameNameIgnoringCase(
                 line.overlay->itemData(i, kOverlayFile).toString().toStdString(), *file))) {
            entry = i;
            break;
        }
    }
    line.overlay->setCurrentIndex(entry);
    line.overlayBefore = entry;
    updatePlan();
}

std::string PupConvertDialog::keepOwnOverlay(const std::string& name, const std::string& bytes)
{
    // The name it gets among the pack's overlays and the own ones chosen before.
    std::vector<model::Asset> assets = sourceAssets();
    for (const OwnOverlay& own : m_ownOverlays) {
        model::Asset asset;
        asset.path = "pack/" + own.file;
        asset.bytes = own.bytes;
        assets.push_back(std::move(asset));
    }
    const std::size_t before = assets.size();
    const std::string file = runtime::addPupOverlay(assets, "pack/", name, bytes);
    if (assets.size() > before) {
        m_ownOverlays.push_back({name, assets.back().bytes, file});
        fillOverlays();
    }
    return file;
}

bool PupConvertDialog::addOwnOverlay(runtime::PupWindow window, const QString& path)
{
    const std::optional<std::string> bytes = readBytes(path);
    if (!bytes || !runtime::readPupOverlayInfo(*bytes) ||
        QImage::fromData(QByteArray::fromStdString(*bytes), "PNG").isNull()) {
        return false;
    }
    setOverlay(window, keepOwnOverlay(QFileInfo(path).fileName().toStdString(), *bytes));
    return true;
}

void PupConvertDialog::chooseOwnOverlay(runtime::PupWindow window)
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Choose an Overlay"), QString(),
                                                      tr("PNG pictures (*.png)"));
    if (!path.isEmpty() && !addOwnOverlay(window, path)) {
        QMessageBox::warning(this, tr("Choose an Overlay"),
                             tr("%1 is no PNG picture. An overlay is a PNG with transparent "
                                "places where the videos show.")
                                 .arg(QFileInfo(path).fileName()));
    }
}

void PupConvertDialog::restoreOverlays()
{
    // A pack converted before names its overlays; one of the user's own is in the converted pack.
    const QDir target(m_target->text().trimmed());
    QFile ini(target.filePath(QString::fromUtf8(runtime::kPupScreensIni)));
    if (!m_pack || !m_pack->usable() || m_target->text().trimmed().isEmpty() ||
        !ini.open(QIODevice::ReadOnly)) {
        return;
    }
    const std::optional<runtime::PupLayout> layout =
        runtime::parsePupScreensIni(ini.readAll().toStdString());
    if (!layout) {
        return;
    }
    const runtime::PupPack pack = runtime::readPupPack(sourceAssets(), "pack/");
    for (const runtime::PupWindow window : runtime::pupWindows()) {
        const std::optional<std::string>& overlay = layout->monitor(window).overlay;
        if (!overlay) {
            continue;
        }
        const QString file = QString::fromStdString(*overlay);
        if (overlay->empty() || std::count(pack.files.begin(), pack.files.end(), *overlay) > 0) {
            setOverlay(window, overlay);
        } else if (!QDir::isAbsolutePath(file) && !file.contains(QLatin1String(".."))) {
            addOwnOverlay(window, target.filePath(file));
        }
    }
}

QImage PupConvertDialog::overlayImage(const std::vector<model::Asset>& assets,
                                      const std::string& file)
{
    if (file.empty()) {
        return {};
    }
    if (const auto known = m_overlayImages.find(file); known != m_overlayImages.end()) {
        return known->second;
    }
    QImage image;
    for (const model::Asset& asset : assets) {
        if (asset.path == "pack/" + file) {
            if (const std::optional<std::string> bytes = project::readAsset(asset)) {
                image = QImage::fromData(QByteArray::fromStdString(*bytes));
            }
            break;
        }
    }
    if (image.width() > kOverlayPreviewWidth) {
        image = image.scaledToWidth(kOverlayPreviewWidth, Qt::SmoothTransformation);
    }
    if (!image.isNull()) {
        image = image.convertToFormat(QImage::Format_ARGB32);
    }
    m_overlayImages[file] = image;
    return image;
}

void PupConvertDialog::readSource()
{
    const QString text = m_source->text().trimmed();
    if (text == m_readSource && m_pack) {
        return;
    }
    m_readSource = text;
    m_pack.reset();
    m_ownOverlays.clear();
    m_overlayImages.clear();
    // Another pack: converting is the next step again.
    m_convert->setText(tr("Convert"));
    m_convert->setDefault(true);
    m_close->setDefault(false);
    m_progress->setVisible(false);
    m_log->setVisible(false);
    m_option->clear();
    std::error_code error;
    if (!text.isEmpty() && std::filesystem::exists(pathOf(text), error)) {
        m_pack = std::make_shared<runtime::PupPackSource>(runtime::readPupPackSource(pathOf(text)));
    }
    const bool usable = m_pack && m_pack->usable();
    QStringList lines;
    if (m_pack) {
        for (const text::Message& note : m_pack->notes) {
            lines << translated(note);
        }
    }
    if (usable) {
        const runtime::PupPackCandidate& pack =
            m_pack->packs[static_cast<std::size_t>(m_pack->chosen)];
        if (!pack.folder.empty() || m_pack->zip) {
            lines.prepend(tr("The pack: %1 (%2 media files)")
                              .arg(QString::fromStdString(pack.name))
                              .arg(pack.mediaFiles));
        }
        if (!m_pack->captureFrom.empty()) {
            std::string sibling = m_pack->captureFrom;
            if (!sibling.empty() && sibling.back() == '/') {
                sibling.pop_back();
            }
            lines << tr("Its DMD images (PuPCapture) come from %1.")
                         .arg(QFileInfo(QString::fromStdString(sibling)).fileName());
        }
        for (const runtime::PupPackOption& candidate : m_pack->options) {
            m_option->addItem(tr("%1 (%2)").arg(QString::fromStdString(candidate.name),
                                                windowList(candidate.windows)));
            for (const std::string& line : candidate.unknownLines) {
                lines << tr("%1 also does what is not applied here: %2")
                             .arg(QString::fromStdString(candidate.script),
                                  QString::fromStdString(line));
            }
        }
        m_nameShown.clear();
        m_name->setText(QString::fromStdString(m_pack->suggestedName));
    }
    m_found->setText(lines.join(QLatin1Char('\n')));
    m_found->updateGeometry();
    m_found->setVisible(!lines.isEmpty());
    m_readme->setVisible(usable && !m_pack->readme.empty());
    const bool options = usable && !m_pack->options.empty();
    m_option->setVisible(options);
    m_optionLabel->setVisible(options);
    for (WindowRow& line : m_rows) {
        line.overlay->setVisible(usable);
    }
    fillOverlays();
    restoreOverlays();
}

void PupConvertDialog::showReadme()
{
    if (!m_pack) {
        return;
    }
    QMessageBox box(this);
    box.setWindowTitle(tr("The Pack's Readme"));
    box.setText(tr("Its Windows steps (dmddevice files, PinUP folders, batch files) are not "
                   "needed: this dialog does what the machine needs."));
    box.setDetailedText(QString::fromStdString(m_pack->readme));
    box.exec();
}

void PupConvertDialog::setSound(bool on)
{
    m_sound->setChecked(on);
}

QString PupConvertDialog::dmdIniText() const
{
    const QString triggers = m_triggers->currentData().toString();
    QStringList lines;
    lines << QStringLiteral("[PUP]") << QStringLiteral("Enabled = 1")
          << QStringLiteral("Triggers = %1").arg(triggers);
    if (!m_sound->isChecked()) {
        lines << QStringLiteral("Sound = 0");
    }
    return lines.join(QLatin1Char('\n'));
}

void PupConvertDialog::updatePlan()
{
    if (!m_plan || !m_convert) {
        return;
    }
    if (m_source->text().trimmed().isEmpty()) {
        m_plan->setText(tr("Choose the PUP pack: its folder or the downloaded zip."));
        m_preview->show({}, {});
        fillVideos({}, runtime::PupCodec::Hevc);
        m_convert->setEnabled(false);
        return;
    }
    if (!m_pack || !m_pack->usable()) {
        m_plan->setText(tr("This is no PUP pack: no folder in it has a screens.pup."));
        m_preview->show({}, {});
        fillVideos({}, runtime::PupCodec::Hevc);
        m_convert->setEnabled(false);
        return;
    }
    const runtime::PupLayout layout = pupLayout();
    const std::vector<model::Asset> assets =
        runtime::applyPupOverlays(packAssets(), "pack/", layout);
    const runtime::PupPack pack = runtime::readPupPack(assets, "pack/");
    const runtime::PupPack untouched = runtime::readPupPack(sourceAssets(), "pack/");
    const runtime::PupConversionPlan plan = runtime::planPupConversion(pack, layout);
    std::map<runtime::PupWindow, QImage> overlays;
    QStringList overlayLines;
    for (const runtime::PupWindow window : runtime::pupWindows()) {
        const std::string packs = runtime::pupWindowOverlay(untouched, layout, window);
        QString packText = tr("The pack has no overlay here");
        if (runtime::pupOverlayGoes(untouched, layout, window) && !packs.empty()) {
            packText = tr("None: full screen");
        } else if (!packs.empty()) {
            packText = tr("The pack's: %1")
                           .arg(QFileInfo(QString::fromStdString(packs)).fileName());
        }
        row(window).overlay->setItemText(0, packText);

        const std::string file = runtime::pupWindowOverlay(pack, layout, window);
        if (file.empty()) {
            continue;
        }
        const QImage image = overlayImage(assets, file);
        overlays[window] = image;
        overlayLines << tr("Overlay of the %1: %2")
                            .arg(windowLabel(window),
                                 QFileInfo(QString::fromStdString(file)).fileName());
        bool root = true;
        for (const runtime::PupScreenPlacement& placement : plan.placements) {
            if (placement.window != window) {
                continue;
            }
            const int hidden = hiddenPercent(image, placement, layout.monitor(window));
            if (root && hidden >= 99) {
                overlayLines << tr("It has no transparent places: it covers the whole window.");
                break;
            }
            if (!root && hidden >= 2) {
                QString screen = QString::fromStdString(placement.screen);
                if (!placement.description.empty()) {
                    screen += QStringLiteral(" (%1)")
                                  .arg(QString::fromStdString(placement.description));
                }
                overlayLines << tr("It hides %1 % of screen %2.").arg(hidden).arg(screen);
            }
            root = false;
        }
    }
    m_preview->show(layout, plan.placements, std::move(overlays));
    fillVideos(plan, layout.codec);
    int convert = 0;
    int copy = 0;
    int leaveOut = 0;
    for (const runtime::PupFilePlan& item : plan.files) {
        switch (item.action) {
        case runtime::PupFileAction::Convert:
            ++convert;
            break;
        case runtime::PupFileAction::Copy:
            ++copy;
            break;
        case runtime::PupFileAction::LeaveOut:
            ++leaveOut;
            break;
        }
    }
    QStringList lines;
    for (const runtime::PupScreenPlacement& placement : plan.placements) {
        QString screen = QString::fromStdString(placement.screen);
        if (!placement.description.empty()) {
            screen += QStringLiteral(" (%1)").arg(QString::fromStdString(placement.description));
        }
        lines << (placement.fullscreen ? tr("Screen %1 in the %2: %3 x %4, full screen")
                                       : tr("Screen %1 in the %2: %3 x %4"))
                     .arg(screen, windowLabel(placement.window))
                     .arg(placement.width)
                     .arg(placement.height);
    }
    lines << overlayLines;
    if (plan.placements.empty()) {
        lines << tr("The pack shows nothing in the windows chosen.");
    }
    if (m_fullscreen->isChecked() && layout.fullscreen.empty()) {
        lines << tr("Full screen: the pack places no screen in the windows chosen; it shows "
                    "them as they are.");
    }
    if (!plan.screensOff.empty()) {
        QStringList off;
        for (const std::string& screen : plan.screensOff) {
            off << QString::fromStdString(screen);
        }
        lines << tr("Switched off: screen %1").arg(off.join(QStringLiteral(", ")));
    }
    lines << tr("%1 videos to convert, %2 files copied, %3 left out")
                 .arg(convert)
                 .arg(copy)
                 .arg(leaveOut);
    const bool hasCapture = std::any_of(pack.files.begin(), pack.files.end(),
                                        [](const std::string& file) {
                                            return file.rfind("PuPCapture/", 0) == 0;
                                        });
    if (!hasCapture && m_triggers->currentData().toString() == QLatin1String("pack")) {
        lines << tr("The pack has no DMD images (PuPCapture): its own images cannot fire its "
                    "triggers.");
    }
    m_plan->setText(lines.join(QLatin1Char('\n')));
    m_convert->setEnabled(!m_target->text().trimmed().isEmpty() && !plan.placements.empty() &&
                          !m_thread);
}

void PupConvertDialog::fillVideos(const runtime::PupConversionPlan& plan, runtime::PupCodec codec)
{
    // The same videos at the same sizes for the same folder keep what a run said of them.
    QString made = m_readSource + QLatin1Char('\n') + m_target->text().trimmed();
    QList<QTreeWidgetItem*> rows;
    std::map<std::string, QTreeWidgetItem*> byFile;
    for (const runtime::PupFilePlan& item : plan.files) {
        if (item.action == runtime::PupFileAction::LeaveOut || !runtime::isPupVideo(item.file)) {
            continue;
        }
        const QString file = QString::fromStdString(item.file);
        const QString planned =
            item.action == runtime::PupFileAction::Convert
                ? videoText(runtime::describePupVideo(codec, item.width, item.height), 0)
                : tr("as it is");
        QStringList screens;
        for (const std::string& screen : item.screens) {
            screens << QString::fromStdString(screen);
        }
        auto* row = new QTreeWidgetItem;
        row->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        row->setText(VideoFile, file);
        row->setToolTip(VideoFile, file);
        row->setData(VideoResult, kVideoPlanned, planned);
        row->setText(VideoScreens, screens.join(QStringLiteral(", ")));
        rows << row;
        byFile[item.file] = row;
        made += QLatin1Char('\n') + file + QLatin1Char('|') + planned + QLatin1Char('|') +
                row->text(VideoScreens);
    }
    if (made == m_videosFor) {
        qDeleteAll(rows);
        return;
    }
    m_videosFor = made;
    m_videos->clear();
    m_videos->addTopLevelItems(rows);
    m_videoRows = std::move(byFile);
    resetVideos();
    m_tabs->setTabText(1, rows.isEmpty() ? tr("Videos") : tr("Videos (%1)").arg(rows.size()));
}

void PupConvertDialog::resetVideos()
{
    for (const auto& [file, row] : m_videoRows) {
        row->setCheckState(VideoFile, Qt::Unchecked);
        row->setText(VideoSource, QString());
        row->setText(VideoResult, row->data(VideoResult, kVideoPlanned).toString());
        row->setText(VideoState, tr("to do"));
        row->setToolTip(VideoState, QString());
    }
}

void PupConvertDialog::showProgress(const runtime::PupConvertProgress& progress)
{
    const int total = static_cast<int>(progress.total);
    const QString file = QString::fromStdString(progress.file);
    m_progress->setRange(0, std::max(1, total));
    m_progress->setValue(static_cast<int>(progress.done));
    m_progress->setFormat(file.isEmpty() ? QStringLiteral("%p%")
                                         : file + QStringLiteral(" (%p%)"));
    const auto found = m_videoRows.find(progress.file);
    if (found == m_videoRows.end()) {
        return;
    }
    QTreeWidgetItem* row = found->second;
    if (progress.state == runtime::PupFileState::Running) {
        row->setText(VideoState, tr("running..."));
        m_videos->setCurrentItem(row);
        m_videos->scrollToItem(row);
        return;
    }
    if (progress.source) {
        row->setText(VideoSource,
                     videoText(runtime::describePupVideo(*progress.source), progress.sourceBytes));
    }
    const QString planned = row->data(VideoResult, kVideoPlanned).toString();
    if (progress.state == runtime::PupFileState::Failed) {
        row->setText(VideoState, tr("failed: %1").arg(QString::fromStdString(progress.message)));
        row->setToolTip(VideoState, row->text(VideoState));
        row->setText(VideoResult, QString());
        return;
    }
    row->setCheckState(VideoFile, Qt::Checked);
    QString result = planned;
    if (progress.state == runtime::PupFileState::Copied && progress.source) {
        // Right already, or with transparency: what went in is what came out.
        result = videoText(runtime::describePupVideo(*progress.source), 0);
    }
    const QString bytes = videoText({}, progress.resultBytes);
    row->setText(VideoResult, bytes.isEmpty() ? result : result + QStringLiteral(", ") + bytes);
    switch (progress.state) {
    case runtime::PupFileState::Converted:
        row->setText(VideoState, tr("converted"));
        break;
    case runtime::PupFileState::Copied:
        row->setText(VideoState, progress.source && progress.source->alpha
                                     ? tr("copied, has transparency")
                                     : tr("copied"));
        break;
    default:
        row->setText(VideoState, tr("unchanged"));
        break;
    }
}

QStringList PupConvertDialog::videoRows() const
{
    QStringList rows;
    for (int i = 0; i < m_videos->topLevelItemCount(); ++i) {
        const QTreeWidgetItem* row = m_videos->topLevelItem(i);
        QStringList cells;
        for (int column = 0; column < VideoColumns; ++column) {
            cells << row->text(column);
        }
        rows << (row->checkState(VideoFile) == Qt::Checked ? QStringLiteral("[x] ")
                                                           : QStringLiteral("[ ] ")) +
                    cells.join(QStringLiteral(" | "));
    }
    return rows;
}

void PupConvertDialog::setBusy(bool busy)
{
    m_convert->setEnabled(!busy);
    m_close->setText(busy ? tr("Cancel") : tr("Close"));
    for (QWidget* widget : std::initializer_list<QWidget*>{
             m_source, m_target, m_name, m_option, m_codec, m_fullscreen, m_fit, m_triggers,
             m_sound}) {
        widget->setEnabled(!busy);
    }
    for (WindowRow& line : m_rows) {
        line.shown->setEnabled(!busy);
        for (QWidget* widget : std::initializer_list<QWidget*>{line.preset, line.width,
                                                               line.height, line.overlay}) {
            widget->setEnabled(!busy && line.shown->isChecked());
        }
    }
    if (!busy) {
        m_fit->setEnabled(m_fullscreen->isChecked());
    }
    m_progress->setVisible(true);
}

void PupConvertDialog::convert()
{
    if (m_thread) {
        return;
    }
    text::Message error;
    const QString ffmpeg = findFfmpeg(loadRunSettings());
    runtime::PupMediaTools tools =
        runtime::ffmpegPupTools(pathOf(ffmpeg), {}, &error, windowsLayout().codec);
    m_log->setVisible(true);
    if (!tools.encode) {
        m_log->setPlainText(translated(error) + QLatin1Char('\n') +
                            tr("Set where ffmpeg is in Settings -> Run -> ffmpeg. It needs "
                               "libx265 or libx264 (Homebrew's and most Linux distributions' "
                               "ffmpeg have both)."));
        return;
    }
    m_log->clear();
    m_cancel = false;
    m_report = std::make_shared<runtime::PupConvertReport>();
    const std::filesystem::path target = pathOf(m_target->text());
    const runtime::PupLayout layout = pupLayout();
    const std::vector<model::Asset> assets = packAssets();
    std::shared_ptr<runtime::PupConvertReport> report = m_report;
    // The source stays open (a zip is read from) until the thread is done with it.
    std::shared_ptr<runtime::PupPackSource> keep = m_pack;
    m_thread = QThread::create([this, assets, target, layout, tools, report, keep] {
        *report = runtime::convertPupPackAssets(
            assets, "pack/", target, layout, tools,
            [this](const runtime::PupConvertProgress& progress) {
                QMetaObject::invokeMethod(
                    this, [this, progress] { showProgress(progress); }, Qt::QueuedConnection);
            },
            &m_cancel);
    });
    connect(m_thread, &QThread::finished, this, &PupConvertDialog::conversionFinished);
    resetVideos();
    m_tabs->setCurrentIndex(1);
    setBusy(true);
    m_thread->start();
}

void PupConvertDialog::conversionFinished()
{
    m_thread->deleteLater();
    m_thread = nullptr;
    const runtime::PupConvertReport& report = *m_report;
    QStringList lines;
    for (const text::Message& note : report.notes) {
        lines << translated(note);
    }
    if (report.cancelled) {
        lines << tr("Cancelled. Converting into the same folder again goes on where it stopped.");
    }
    lines << tr("%1 converted, %2 copied, %3 unchanged, %4 left out")
                 .arg(report.converted)
                 .arg(report.copied)
                 .arg(report.unchanged)
                 .arg(report.leftOut.size());
    for (const std::string& file : report.alpha) {
        lines << tr("Kept with its transparency, decoded in software on the Pi: %1")
                     .arg(QString::fromStdString(file));
    }
    for (const auto& [file, message] : report.failed) {
        lines << tr("Failed: %1: %2").arg(QString::fromStdString(file),
                                          QString::fromStdString(message));
    }
    if (!report.cancelled && report.failed.empty() && report.notes.empty()) {
        const QString name = QFileInfo(m_target->text().trimmed()).fileName();
        lines << QString()
              << tr("On a PPUC/DMD machine: copy the folder to pup/pupvideos/%1 on the SD card's "
                    "boot partition. ppuc-dmd finds it when it runs the ROM %1 ([Game] Rom in "
                    "ppuc-dmd.ini, or the folder of the Serum colorization). Its ppuc-dmd.ini "
                    "needs:")
                     .arg(name)
              << dmdIniText();
    }
    m_log->setPlainText(lines.join(QLatin1Char('\n')));
    const bool done = !report.cancelled && report.failed.empty() && report.notes.empty();
    m_progress->setFormat(done ? tr("Done") : QStringLiteral("%p%"));
    setBusy(false);
    m_progress->setVisible(!report.cancelled && report.notes.empty());
    // Done: closing is what is left, so Close is the button Return presses; converting again
    // (into the same folder, only what changed) stays possible.
    m_convert->setText(done ? tr("Convert Again") : tr("Convert"));
    m_convert->setDefault(!done);
    m_close->setDefault(done);
    if (done) {
        m_close->setFocus();
    }
    updatePlan();
}

void PupConvertDialog::reject()
{
    if (m_thread) {
        // Cancel first; the dialog closes once the file being converted is done.
        m_cancel = true;
        m_close->setEnabled(false);
        connect(m_thread, &QThread::finished, this, [this] {
            m_close->setEnabled(true);
        });
        return;
    }
    QDialog::reject();
}

} // namespace ppucconfig::app
