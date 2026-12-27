#include "RulesPlayfieldWindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <set>

#include "ComponentEditor.h"
#include "LuaEditor.h"
#include "Run.h"
#include "Translations.h"
#include "lsp/LuaWorkspace.h"
#include "model/Lamps.h"
#include "runtime/Variants.h"

namespace ppucconfig::app {

using model::Component;
using model::ComponentKind;

namespace {

constexpr int kFrameMs = 40;
// How long the rules run before a mode is started: the ball is in play and the game's own start
// (a skill shot, a fanfare) has begun.
constexpr int kSettleMs = 1500;
constexpr int kModeRole = Qt::UserRole;
constexpr int kShotRole = Qt::UserRole + 1;
constexpr int kGameRole = Qt::UserRole + 2;

// As in the Virtual Machine.
const QColor kDark(0x5a, 0x5e, 0x66);
const QColor kLit(0xff, 0xc8, 0x2c);
const QColor kShot(0x25, 0x63, 0xeb);

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

QColor colorOf(const std::string& hex)
{
    return hex.size() == 6 ? QColor(QLatin1Char('#') + fromUtf8(hex)) : QColor();
}

// "car_chase" as a player would read it, where a mode has no title.
QString readable(const std::string& name)
{
    QString text = fromUtf8(name);
    text.replace(QLatin1Char('_'), QLatin1Char(' '));
    if (!text.isEmpty()) {
        text[0] = text[0].toUpper();
    }
    return text;
}

QString titleOf(const sim::RulesMode& mode)
{
    return mode.title.empty() ? readable(mode.name) : fromUtf8(mode.title);
}

bool isOn(const sim::RulesLamp& lamp, int64_t now)
{
    const int64_t cycle = int64_t{lamp.onMs} + lamp.offMs;
    return lamp.onMs == 0 || cycle <= 0 || now % cycle < lamp.onMs;
}

} // namespace

RulesPlayfieldWindow::RulesPlayfieldWindow(std::function<const model::Game*()> game,
                                           QWidget* parent)
    : QWidget(parent, Qt::Window)
    , m_game(std::move(game))
{
    setObjectName(QStringLiteral("rulesPlayfield"));
    setWindowTitle(tr("Rules on the Playfield"));
    resize(1280, 820);

    m_variant = new QComboBox(this);
    m_variant->setObjectName(QStringLiteral("variant"));
    m_again = new QPushButton(tr("Start &Again"), this);
    m_again->setToolTip(tr("Starts the rules, and in them the chosen mode, from the beginning."));
    m_pause = new QPushButton(tr("&Pause"), this);
    m_pause->setCheckable(true);
    m_onlyOwn = new QCheckBox(tr("&Only this mode's lamps"), this);
    m_onlyOwn->setToolTip(tr("Without it, the lamps the rest of the rules light are shown too, "
                             "smaller."));
    m_notice = new QLabel(this);
    m_notice->setObjectName(QStringLiteral("notice"));
    m_notice->setWordWrap(true);
    m_notice->hide();
    m_filter = new QLineEdit(this);
    m_filter->setPlaceholderText(tr("Filter"));
    m_filter->setClearButtonEnabled(true);
    m_modes = new QTreeWidget(this);
    m_modes->setObjectName(QStringLiteral("modes"));
    m_modes->setHeaderHidden(true);
    m_canvas = new PlayfieldCanvas(this);
    m_canvas->setObjectName(QStringLiteral("rulesCanvas"));
    m_canvas->setLive(true);
    m_canvas->setEmptyText(
        tr("No playfield picture: take one on the Playfield page (From VPX Table)."));
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("status"));
    m_status->setWordWrap(true);
    m_device = new QLabel(this);
    m_device->setWordWrap(true);
    m_details = new QTextBrowser(this);
    m_details->setObjectName(QStringLiteral("details"));
    m_details->setOpenLinks(false);
    m_file = new QLabel(this);
    m_open = new QPushButton(tr("&Edit Rule"), this);
    m_lua = new LuaTextEdit(this);
    m_lua->setObjectName(QStringLiteral("lua"));
    m_lua->setReadOnly(true);
    m_lua->setLineWrapMode(QPlainTextEdit::NoWrap);
    new LuaHighlighter(m_lua->document());
    m_problems = new QListWidget(this);
    m_problems->setObjectName(QStringLiteral("problems"));
    m_problems->setMaximumHeight(96);
    m_problems->hide();

    auto* bar = new QHBoxLayout;
    bar->addWidget(new QLabel(tr("Variant:"), this));
    bar->addWidget(m_variant);
    bar->addSpacing(12);
    bar->addWidget(m_again);
    bar->addWidget(m_pause);
    bar->addWidget(m_onlyOwn);
    bar->addStretch(1);

    auto column = [this](std::initializer_list<QWidget*> widgets, QWidget* wide) {
        auto* box = new QWidget(this);
        auto* layout = new QVBoxLayout(box);
        layout->setContentsMargins(0, 0, 0, 0);
        for (QWidget* widget : widgets) {
            layout->addWidget(widget, widget == wide ? 1 : 0);
        }
        return box;
    };
    auto* ruleBar = new QWidget(this);
    auto* ruleLayout = new QHBoxLayout(ruleBar);
    ruleLayout->setContentsMargins(0, 0, 0, 0);
    ruleLayout->addWidget(m_file, 1);
    ruleLayout->addWidget(m_open);
    auto* right = new QSplitter(Qt::Vertical, this);
    right->addWidget(m_details);
    right->addWidget(column({ruleBar, m_lua}, m_lua));
    right->setSizes({400, 380});

    auto* splitter = new QSplitter(this);
    splitter->addWidget(column({m_filter, m_modes}, m_modes));
    splitter->addWidget(column({m_canvas, m_status, m_device}, m_canvas));
    splitter->addWidget(right);
    splitter->setSizes({260, 520, 500});
    splitter->setStretchFactor(1, 1);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(bar);
    layout->addWidget(m_notice);
    layout->addWidget(splitter, 1);
    layout->addWidget(m_problems);

    m_clock.setInterval(kFrameMs);
    connect(&m_clock, &QTimer::timeout, this, [this] { advance(kFrameMs); });
    m_later.setSingleShot(true);
    m_later.setInterval(400);
    connect(&m_later, &QTimer::timeout, this, &RulesPlayfieldWindow::refresh);
    connect(m_variant, &QComboBox::currentIndexChanged, this, [this](int) {
        m_files.clear();
        refresh();
    });
    connect(m_again, &QPushButton::clicked, this, &RulesPlayfieldWindow::restart);
    connect(m_pause, &QPushButton::toggled, this,
            [this](bool paused) { paused ? m_clock.stop() : m_clock.start(); });
    connect(m_onlyOwn, &QCheckBox::toggled, this, &RulesPlayfieldWindow::updateDots);
    connect(m_filter, &QLineEdit::textChanged, this, &RulesPlayfieldWindow::fillModes);
    connect(m_modes, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem* item) { chosen(item); });
    connect(m_open, &QPushButton::clicked, this, [this] {
        if (!m_place.ruleId.empty()) {
            Q_EMIT openRequested(m_place.ruleId, m_place.line);
        }
    });
    connect(m_problems, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        const sim::RulesPlace place =
            m_preview ? m_preview->placeOf(toUtf8(item->text())) : sim::RulesPlace();
        if (!place.ruleId.empty()) {
            Q_EMIT openRequested(place.ruleId, place.line);
        }
    });
    connect(m_canvas, &PlayfieldCanvas::dotSelected, this, [this](const std::string& id) {
        m_canvas->setSelected(id);
        const auto device = std::find_if(m_devices.begin(), m_devices.end(),
                                         [&](const Device& d) { return d.id == id; });
        if (device == m_devices.end() || !m_preview) {
            m_device->clear();
            return;
        }
        // What it is, and the shots it belongs to.
        QStringList shots;
        for (const sim::RulesShot& shot : m_preview->shots()) {
            const auto has = [&](const std::vector<int>& numbers) {
                return std::any_of(numbers.begin(), numbers.end(), [&](int number) {
                    return std::find(device->numbers.begin(), device->numbers.end(), number) !=
                           device->numbers.end();
                });
            };
            if (device->isSwitch ? has(shot.switches) || has(shot.after) : has(shot.lamps)) {
                shots << fromUtf8(shot.name);
            }
        }
        m_device->setText(shots.isEmpty()
                              ? device->name
                              : tr("%1 (shot: %2)")
                                    .arg(device->name, shots.join(QStringLiteral(", "))));
    });
}

RulesPlayfieldWindow::~RulesPlayfieldWindow() = default;

void RulesPlayfieldWindow::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (!m_pause->isChecked()) {
        m_clock.start();
    }
}

void RulesPlayfieldWindow::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    m_clock.stop();
}

void RulesPlayfieldWindow::refreshLater()
{
    if (isVisible()) {
        m_later.start();
    }
}

void RulesPlayfieldWindow::fillVariants()
{
    const QSignalBlocker block(m_variant);
    const QString previous = m_variant->currentData().toString();
    m_variant->clear();
    if (const model::Game* game = m_game()) {
        for (const Component* variant : runtime::variants(*game)) {
            if (runtime::variantEngine(*variant) == "script") {
                m_variant->addItem(ComponentEditor::componentLabel(*variant),
                                   fromUtf8(variant->id));
            }
        }
    }
    m_variant->setCurrentIndex(m_variant->count() == 0
                                   ? -1
                                   : std::max(0, m_variant->findData(previous)));
}

void RulesPlayfieldWindow::refresh()
{
    m_later.stop();
    fillVariants();
    const model::Game* game = m_game();
    const std::string variant = toUtf8(m_variant->currentData().toString());
    if (!game || variant.empty()) {
        m_resolved.reset();
        m_preview.reset();
        m_files.clear();
        m_devices.clear();
        m_state = {};
        m_variantId.clear();
        fillModes();
        m_canvas->setPicture({});
        updateDots();
        showDetails();
        updateStatus();
        updateProblems();
        m_notice->setText(tr("This project has no variant with Lua rules."));
        m_notice->show();
        return;
    }
    m_resolved = runtime::resolveVariant(*game, variant);
    loadDevices();

    const std::filesystem::path kit =
        m_kitFolder ? *m_kitFolder : kitFolderBesidePpuc(loadRunSettings());
    std::vector<sim::RulesFile> files = sim::rulesFiles(*m_resolved, kit);
    const bool same = m_preview && variant == m_variantId && files.size() == m_files.size() &&
                      std::equal(files.begin(), files.end(), m_files.begin(),
                                 [](const sim::RulesFile& a, const sim::RulesFile& b) {
                                     return a.name == b.name && a.text == b.text;
                                 });
    m_variantId = variant;

    QStringList notices;
    const bool kitFound =
        std::any_of(files.begin(), files.end(), [](const sim::RulesFile& f) { return f.kit; });
    if (lsp::usesKit(*m_resolved) && !kitFound) {
        notices << tr("The rules need PPUC's game kit, and there is none beside ppuc-pinmame "
                      "(lua/kit): choose the ppuc-pinmame of a ppuc release in the settings.");
    } else if (!lsp::usesKit(*m_resolved)) {
        notices << tr("These rules do not use PPUC's game kit, so there is no list of modes: only "
                      "the lamps of the attract mode and of a started game are shown.");
    }
    if (m_devices.empty()) {
        notices << tr("No switch or lamp has a place on the playfield yet: place them on the "
                      "Playfield page.");
    }
    m_notice->setText(notices.join(QLatin1Char('\n')));
    m_notice->setVisible(!notices.isEmpty());

    if (same) {
        updateDots();
        showDetails();
        return;
    }
    m_files = std::move(files);
    restart();
    fillModes();
}

void RulesPlayfieldWindow::loadDevices()
{
    m_devices.clear();
    m_switchNames.clear();
    m_lampNames.clear();
    const PlayfieldPage::Picture picture = PlayfieldPage::playfieldPicture(*m_resolved);
    m_canvas->setPicture(picture.pixmap, true);
    for (const Component& component : m_resolved->components()) {
        Device device;
        device.isSwitch = component.kind == ComponentKind::Switch ||
                          component.kind == ComponentKind::MatrixSwitch;
        if (device.isSwitch) {
            device.numbers = {model::intField(component.fields, "number")};
        } else {
            device.numbers = model::lampsOf(component);
        }
        if (device.numbers.empty() || !m_resolved->isActive(component)) {
            continue;
        }
        device.id = component.id;
        device.name = ComponentEditor::componentLabel(component);
        for (const int64_t number : device.numbers) {
            (device.isSwitch ? m_switchNames : m_lampNames)
                .emplace(static_cast<int>(number), device.name);
        }
        const std::optional<QPointF> at = PlayfieldPage::pointOf(component, picture.corners);
        if (!at) {
            continue;
        }
        device.at = *at;
        device.marker = PlayfieldPage::markerOf(*m_resolved, component);
        device.mixed = model::mixesLamps(component.fields) && device.numbers.size() == 3;
        device.label = device.isSwitch ? QString::number(device.numbers.front())
                                       : fromUtf8(model::lampText(component.fields));
        if (component.kind == ComponentKind::Led && !device.mixed) {
            device.color = colorOf(model::textField(component.fields, "color"));
        }
        m_devices.push_back(std::move(device));
    }
}

void RulesPlayfieldWindow::fillModes()
{
    const QSignalBlocker block(m_modes);
    m_modes->clear();
    if (!m_preview) {
        return;
    }
    const QString filter = m_filter->text().trimmed();
    QTreeWidgetItem* current = nullptr;
    auto add = [&](QTreeWidgetItem* parent, const QString& text, int role,
                   const std::string& name) {
        const QString plain = fromUtf8(name);
        if (!filter.isEmpty() && !text.contains(filter, Qt::CaseInsensitive) &&
            !plain.contains(filter, Qt::CaseInsensitive)) {
            return;
        }
        auto* item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_modes);
        item->setText(0, text);
        item->setData(0, role, plain);
        item->setToolTip(0, plain);
        if (role == kGameRole   ? m_gameOnly
            : role == kShotRole ? name == m_shot
                                : m_shot.empty() && !m_gameOnly && name == m_mode) {
            current = item;
        }
    };
    add(nullptr, tr("Attract mode"), kModeRole, {});
    add(nullptr, tr("Start of a game"), kGameRole, {});
    // The groups in the order the rules define their modes; without one last.
    std::vector<std::string> groups;
    for (const sim::RulesMode& mode : m_preview->modes()) {
        if (!mode.group.empty() &&
            std::find(groups.begin(), groups.end(), mode.group) == groups.end()) {
            groups.push_back(mode.group);
        }
    }
    groups.emplace_back();
    auto heading = [this](const QString& text) {
        auto* item = new QTreeWidgetItem(m_modes, {text});
        item->setFlags(Qt::ItemIsEnabled);
        QFont font = item->font(0);
        font.setBold(true);
        item->setFont(0, font);
        return item;
    };
    auto finish = [](QTreeWidgetItem* item) {
        item->setExpanded(true);
        if (item->childCount() == 0) {
            delete item;
        }
    };
    for (const std::string& group : groups) {
        QTreeWidgetItem* parent =
            heading(group.empty() ? tr("Modes without a group") : readable(group));
        for (const sim::RulesMode& mode : m_preview->modes()) {
            if (mode.group == group) {
                add(parent, titleOf(mode), kModeRole, mode.name);
            }
        }
        finish(parent);
    }
    QTreeWidgetItem* shots = heading(tr("Shots"));
    for (const sim::RulesShot& shot : m_preview->shots()) {
        add(shots, readable(shot.name), kShotRole, shot.name);
    }
    finish(shots);
    if (current) {
        m_modes->setCurrentItem(current);
        m_modes->scrollToItem(current);
    }
}

void RulesPlayfieldWindow::chosen(QTreeWidgetItem* item)
{
    if (!item) {
        return;
    }
    if (item->data(0, kGameRole).isValid()) {
        showGame();
    } else if (item->data(0, kShotRole).isValid()) {
        showShot(toUtf8(item->data(0, kShotRole).toString()));
    } else if (item->data(0, kModeRole).isValid()) {
        showMode(toUtf8(item->data(0, kModeRole).toString()));
    }
}

void RulesPlayfieldWindow::showMode(const std::string& name)
{
    m_mode = name;
    m_gameOnly = false;
    m_shot.clear();
    restart();
    // Not chosen in the list: chosen there too.
    const QTreeWidgetItem* item = m_modes->currentItem();
    if (!item || item->data(0, kModeRole).toString() != fromUtf8(m_mode)) {
        fillModes();
    }
}

void RulesPlayfieldWindow::showGame()
{
    m_mode.clear();
    m_shot.clear();
    m_gameOnly = true;
    restart();
}

void RulesPlayfieldWindow::showShot(const std::string& name)
{
    m_gameOnly = false;
    m_shot = name;
    m_mode.clear();
    restart();
}

void RulesPlayfieldWindow::restart()
{
    m_started = false;
    m_endedAt.reset();
    m_state = {};
    if (!m_resolved) {
        return;
    }
    m_preview = std::make_unique<sim::RulesPreview>(m_files, *m_resolved,
                                                    toUtf8(currentLanguage()));
    // A mode or a shot the rules no longer have.
    if (!m_mode.empty() && !m_preview->mode(m_mode)) {
        m_mode.clear();
    }
    if (!m_shot.empty() && !m_preview->shot(m_shot)) {
        m_shot.clear();
    }
    if (m_gameOnly) {
        m_preview->startGame();
    } else if (m_mode.empty() && m_shot.empty()) {
        m_preview->startAttract();
    } else if (!m_mode.empty()) {
        m_preview->startGame();
        m_preview->advance(kSettleMs);
        // Persistent modes run already.
        m_started = m_preview->running(m_mode) || m_preview->startMode(m_mode);
    }
    m_state = m_preview->snapshot(m_mode);
    showDetails();
    updateDots();
    updateStatus();
    updateProblems();
}

void RulesPlayfieldWindow::advance(int milliseconds)
{
    if (!m_preview || !m_shot.empty()) {
        return;
    }
    m_preview->advance(milliseconds);
    m_state = m_preview->snapshot(m_mode);
    if (m_started && !m_endedAt &&
        std::find(m_state.running.begin(), m_state.running.end(), m_mode) ==
            m_state.running.end()) {
        m_endedAt = m_state.now;
    }
    updateDots();
    updateStatus();
    if (static_cast<int>(m_preview->problems().size()) != m_problems->count()) {
        updateProblems();
    }
}

void RulesPlayfieldWindow::updateDots()
{
    // The switches and lamps of what the mode waits for.
    std::set<int64_t> switches;
    std::set<int64_t> shotLamps;
    const sim::RulesMode* mode = m_preview ? m_preview->mode(m_mode) : nullptr;
    std::vector<std::string> shots;
    if (mode) {
        shots = mode->shots;
        switches.insert(mode->switches.begin(), mode->switches.end());
    }
    if (!m_shot.empty()) {
        shots = {m_shot};
    }
    for (const std::string& name : shots) {
        if (const sim::RulesShot* shot = m_preview ? m_preview->shot(name) : nullptr) {
            switches.insert(shot->switches.begin(), shot->switches.end());
            switches.insert(shot->after.begin(), shot->after.end());
            shotLamps.insert(shot->lamps.begin(), shot->lamps.end());
        }
    }
    std::map<int64_t, const sim::RulesLamp*> lit;
    for (const sim::RulesLamp& lamp : m_state.lamps) {
        lit[lamp.number] = &lamp;
    }
    const QColor modeColor = mode && mode->colors.size() == 1 ? colorOf(mode->colors[0]) : QColor();
    // A mode that does not run here lights nothing: its shots' lamps say where it plays.
    const bool byShots = !m_shot.empty() || (mode && !m_started);

    std::vector<PlayfieldCanvas::Dot> dots;
    dots.reserve(m_devices.size());
    for (const Device& device : m_devices) {
        PlayfieldCanvas::Dot dot;
        dot.id = device.id;
        dot.label = device.label;
        dot.x = device.at.x();
        dot.y = device.at.y();
        dot.marker = device.marker;
        dot.color = kDark;
        dot.faded = true;
        if (device.isSwitch) {
            if (switches.count(device.numbers.front()) == 0) {
                continue;
            }
            dot.color = kShot;
            dot.faded = false;
        } else if (byShots) {
            if (std::any_of(device.numbers.begin(), device.numbers.end(),
                            [&](int64_t number) { return shotLamps.count(number) > 0; })) {
                dot.color = modeColor.isValid() ? modeColor : kLit;
                dot.faded = false;
            }
        } else {
            int parts[3] = {0, 0, 0};
            const sim::RulesLamp* on = nullptr;
            bool own = false;
            for (std::size_t i = 0; i < device.numbers.size(); ++i) {
                const auto lamp = lit.find(device.numbers[i]);
                if (lamp == lit.end()) {
                    continue;
                }
                own = own || lamp->second->own;
                if (isOn(*lamp->second, m_state.now)) {
                    on = lamp->second;
                    parts[std::min<std::size_t>(i, 2)] = 255;
                }
            }
            // Without a mode every lamp counts; a mode's own stays large while it blinks off.
            const bool counts = own || !mode;
            if (on && (counts || !m_onlyOwn->isChecked())) {
                const QColor given = colorOf(on->color);
                dot.color = given.isValid() ? given
                            : device.mixed  ? QColor(parts[0], parts[1], parts[2])
                            : device.color.isValid() ? device.color
                                                     : kLit;
            }
            dot.faded = !(mode ? own : on != nullptr);
        }
        dots.push_back(std::move(dot));
    }
    m_canvas->setDots(std::move(dots));
}

void RulesPlayfieldWindow::updateStatus()
{
    QStringList parts;
    const QString time = tr("%1 s").arg(static_cast<double>(m_state.now) / 1000.0, 0, 'f', 1);
    if (!m_preview) {
        m_status->clear();
        return;
    }
    if (!m_shot.empty()) {
        parts << tr("The switches of the shot and its lamps.");
    } else if (m_gameOnly) {
        parts << tr("A game has started, %1").arg(time);
    } else if (m_mode.empty()) {
        parts << tr("Attract mode, %1").arg(time);
    } else if (!m_started) {
        parts << tr("The mode does not start at the beginning of a game: it needs something the "
                    "game has to reach first. Shown are the shots it waits for.");
    } else if (m_endedAt) {
        parts << tr("The mode ended after %1 s without a shot.")
                     .arg(static_cast<double>(*m_endedAt - kSettleMs) / 1000.0, 0, 'f', 1);
    } else {
        parts << tr("The mode runs, %1").arg(time);
    }
    // What always runs is no news.
    QStringList others;
    for (const std::string& name : m_state.running) {
        const sim::RulesMode* mode = m_preview->mode(name);
        if (name != m_mode && !(mode && mode->persistent)) {
            others << (mode ? titleOf(*mode) : readable(name));
        }
    }
    if (!m_mode.empty() && !others.isEmpty()) {
        parts << tr("Also running: %1").arg(others.join(QStringLiteral(", ")));
    }
    if (const QString text = parts.join(QLatin1Char('\n')); text != m_status->text()) {
        m_status->setText(text);
    }
}

void RulesPlayfieldWindow::updateProblems()
{
    m_problems->clear();
    if (m_preview) {
        for (const std::string& problem : m_preview->problems()) {
            m_problems->addItem(fromUtf8(problem));
        }
    }
    m_problems->setToolTip(tr("What Lua says against the rules. A double-click opens the rule."));
    m_problems->setVisible(m_problems->count() > 0);
}

QString RulesPlayfieldWindow::switchName(int number) const
{
    const auto it = m_switchNames.find(number);
    return it == m_switchNames.end() ? tr("switch %1").arg(number) : it->second;
}

QString RulesPlayfieldWindow::lampName(int number) const
{
    const auto it = m_lampNames.find(number);
    return it == m_lampNames.end() ? tr("lamp %1").arg(number) : it->second;
}

QString RulesPlayfieldWindow::shotLine(const std::string& name) const
{
    const sim::RulesShot* shot = m_preview ? m_preview->shot(name) : nullptr;
    QString line = QStringLiteral("<b>%1</b>").arg(readable(name).toHtmlEscaped());
    if (!shot) {
        return line;
    }
    auto names = [](const std::vector<int>& numbers, auto&& nameOf) {
        QStringList out;
        for (const int number : numbers) {
            out << nameOf(number).toHtmlEscaped();
        }
        return out.join(QStringLiteral(", "));
    };
    if (!shot->switches.empty()) {
        line += QStringLiteral(": ") +
                names(shot->switches, [this](int n) { return switchName(n); });
    }
    if (!shot->after.empty()) {
        line += QLatin1Char(' ') +
                tr("(after %1)").arg(names(shot->after, [this](int n) { return switchName(n); }));
    }
    if (!shot->lamps.empty()) {
        line += QStringLiteral("<br>") +
                tr("Lamps: %1").arg(names(shot->lamps, [this](int n) { return lampName(n); }));
    }
    return line;
}

void RulesPlayfieldWindow::showDetails()
{
    const sim::RulesMode* mode = m_preview ? m_preview->mode(m_mode) : nullptr;
    const sim::RulesShot* shot = m_preview ? m_preview->shot(m_shot) : nullptr;
    QString html;
    if (mode) {
        html += QStringLiteral("<h2>%1</h2>").arg(titleOf(*mode).toHtmlEscaped());
        if (!mode->text.empty()) {
            html += QStringLiteral("<p>%1</p>").arg(fromUtf8(mode->text).toHtmlEscaped());
        }
        QStringList facts;
        facts << tr("Name in the rules: %1").arg(fromUtf8(mode->name).toHtmlEscaped());
        if (!mode->group.empty()) {
            facts << tr("Group: %1").arg(fromUtf8(mode->group).toHtmlEscaped());
        }
        facts << tr("Priority: %1").arg(mode->priority);
        if (!mode->colors.empty()) {
            QString swatches;
            for (const std::string& color : mode->colors) {
                swatches += QStringLiteral("<span style=\"background-color:#%1\">&nbsp;&nbsp;&nbsp;"
                                           "&nbsp;</span> %1 ").arg(fromUtf8(color));
            }
            facts << tr("Color: %1").arg(swatches);
        }
        if (mode->persistent) {
            facts << tr("Runs from the start of a game to its end");
        }
        html += QStringLiteral("<ul><li>%1</li></ul>").arg(facts.join(QStringLiteral("</li><li>")));
        if (!mode->shots.empty()) {
            html += QStringLiteral("<h3>%1</h3><ul>").arg(tr("Shots it waits for"));
            for (const std::string& name : mode->shots) {
                html += QStringLiteral("<li>%1</li>").arg(shotLine(name));
            }
            html += QStringLiteral("</ul>");
        }
        if (!mode->switches.empty()) {
            html += QStringLiteral("<h3>%1</h3><ul>").arg(tr("Switches it listens to"));
            for (const int number : mode->switches) {
                html += QStringLiteral("<li>%1</li>").arg(switchName(number).toHtmlEscaped());
            }
            html += QStringLiteral("</ul>");
        }
        if (!mode->config.empty()) {
            html += QStringLiteral("<h3>%1</h3><table cellpadding=\"2\">").arg(tr("Values"));
            for (const auto& [key, value] : mode->config) {
                html += QStringLiteral("<tr><td>%1&nbsp;&nbsp;</td><td>%2</td></tr>")
                            .arg(fromUtf8(key).toHtmlEscaped(), fromUtf8(value).toHtmlEscaped());
            }
            html += QStringLiteral("</table>");
        }
    } else if (shot) {
        html += QStringLiteral("<h2>%1</h2><p>%2</p>")
                    .arg(readable(shot->name).toHtmlEscaped(), shotLine(shot->name));
        QStringList modes;
        for (const sim::RulesMode& candidate : m_preview->modes()) {
            if (std::find(candidate.shots.begin(), candidate.shots.end(), shot->name) !=
                candidate.shots.end()) {
                modes << titleOf(candidate).toHtmlEscaped();
            }
        }
        if (!modes.isEmpty()) {
            html += QStringLiteral("<h3>%1</h3><ul><li>%2</li></ul>")
                        .arg(tr("Modes that wait for it"), modes.join(QStringLiteral("</li><li>")));
        }
    } else if (m_preview) {
        html += QStringLiteral("<h2>%1</h2><p>%2</p>")
                    .arg(m_gameOnly ? tr("Start of a game") : tr("Attract mode"),
                         tr("Choose a mode on the left: it starts in ppuc's simulator, and the "
                            "playfield shows the lamps it lights and, in blue, the switches it "
                            "waits for."));
    }
    if (html != m_details->property("html").toString()) {
        m_details->setProperty("html", html);
        m_details->setHtml(html);
    }
    showLua(mode ? mode->place : shot ? shot->place : sim::RulesPlace());
}

void RulesPlayfieldWindow::showLua(const sim::RulesPlace& place)
{
    m_place = place;
    const auto file = std::find_if(m_files.begin(), m_files.end(), [&](const sim::RulesFile& f) {
        return !place.file.empty() && f.name == place.file;
    });
    m_open->setEnabled(!place.ruleId.empty());
    const QString text = file == m_files.end() ? QString() : fromUtf8(file->text);
    m_file->setText(file == m_files.end()
                        ? QString()
                        : tr("%1, line %2").arg(fromUtf8(place.file)).arg(place.line));
    if (text != m_lua->toPlainText()) {
        m_lua->setPlainText(text);
    }
    const QTextBlock block = m_lua->document()->findBlockByNumber(std::max(0, place.line - 1));
    if (block.isValid()) {
        QTextCursor cursor(block);
        m_lua->setTextCursor(cursor);
        m_lua->centerCursor();
    }
}

} // namespace ppucconfig::app
