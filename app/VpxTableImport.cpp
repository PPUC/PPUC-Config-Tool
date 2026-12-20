#include "VpxTableImport.h"

#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPolygonF>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QVBoxLayout>

#include <algorithm>
#include <map>
#include <set>
#include <memory>

#include "ComponentEditor.h"
#include "MainWindow.h"
#include "Run.h"
#include "io/Utf8Path.h"
#include "project/TableFolder.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"
#include "wizard/PlayfieldDiagram.h"

namespace ppucconfig::app {

namespace {

constexpr int kRowRole = Qt::UserRole + 1;

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

QString kindLabel(vpx::DeviceKind kind)
{
    switch (kind) {
    case vpx::DeviceKind::Switch:
        return VpxTableImportDialog::tr("Switch");
    case vpx::DeviceKind::Lamp:
        return VpxTableImportDialog::tr("Lamp");
    case vpx::DeviceKind::Flasher:
        return VpxTableImportDialog::tr("Flasher");
    case vpx::DeviceKind::Coil:
        return VpxTableImportDialog::tr("Coil");
    }
    return {};
}

QString pointText(const wizard::Point& point)
{
    return QStringLiteral("%1 / %2").arg(point.x, 0, 'f', 2).arg(point.y, 0, 'f', 2);
}

void tell(QWidget* parent, const QString& title, const QString& text)
{
    QMessageBox::warning(parent, title, text);
}

} // namespace

VpxTableImportDialog::VpxTableImportDialog(const model::Game* game, vpx::UnpackedTable table,
                                           QString tableFile, QWidget* parent,
                                           const std::string& variantId)
    : QDialog(parent)
    , m_game(game)
    , m_table(std::move(table))
    , m_placements(vpx::placements(*game, m_table))
    , m_target(new QComboBox(this))
    , m_positions(new QCheckBox(tr("Take the positions of the devices ticked below"), this))
    , m_devices(new QTableWidget(this))
{
    setObjectName(QStringLiteral("vpxTableImport"));
    setWindowTitle(tr("From VPX Table"));
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel(tr("Table: %1").arg(QFileInfo(tableFile).fileName()), this));

    auto* row = new QHBoxLayout;
    row->addWidget(new QLabel(tr("Playfield picture for"), this));
    m_target->setObjectName(QStringLiteral("vpxPictureTarget"));
    if (m_table.image.empty()) {
        m_target->addItem(tr("(the table has no playfield picture)"), QString());
        m_target->setEnabled(false);
    } else {
        m_target->addItem(tr("The machine: every variant"), QString());
        for (const model::Component* variant : runtime::variants(*game)) {
            m_target->addItem(tr("Only the variant %1")
                                  .arg(fromUtf8(model::textField(variant->fields, "title"))),
                              fromUtf8(variant->id));
        }
        m_target->addItem(tr("Nothing: positions only"), QStringLiteral("-"));
        if (const int own = m_target->findData(fromUtf8(variantId)); !variantId.empty() && own >= 0) {
            m_target->setCurrentIndex(own);
        }
    }
    row->addWidget(m_target, 1);
    layout->addLayout(row);

    m_positions->setObjectName(QStringLiteral("vpxTakePositions"));
    m_positions->setChecked(true);
    layout->addWidget(m_positions);

    m_devices->setObjectName(QStringLiteral("vpxDevices"));
    m_devices->setColumnCount(5);
    m_devices->setHorizontalHeaderLabels(
        {tr("Device"), tr("Parts in the table"), tr("Now"), tr("In the table"), tr("Moved")});
    m_devices->setRowCount(static_cast<int>(m_placements.size()));
    m_devices->verticalHeader()->setVisible(false);
    m_devices->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_devices->setSelectionBehavior(QAbstractItemView::SelectRows);
    int suspicious = 0;
    for (std::size_t i = 0; i < m_placements.size(); ++i) {
        const vpx::Placement& placement = m_placements[i];
        const int r = static_cast<int>(i);
        const model::Component* component = game->find(placement.componentId);
        auto* device = new QTableWidgetItem(
            QStringLiteral("%1 %2: %3")
                .arg(kindLabel(placement.kind))
                .arg(placement.number)
                .arg(component ? fromUtf8(model::textField(component->fields, "description"))
                               : QString()));
        device->setFlags(device->flags() | Qt::ItemIsUserCheckable);
        device->setData(kRowRole, r);
        QStringList parts;
        for (const std::string& part : placement.parts) {
            parts << fromUtf8(part);
        }
        auto* partsItem = new QTableWidgetItem(parts.join(QStringLiteral(", ")));
        partsItem->setToolTip(placement.fromScript ? tr("Found in the table's script")
                                                   : tr("Found by the parts' names"));
        const double moved =
            placement.current ? vpx::distance(*placement.current, placement.position) : 0.0;
        const bool far = placement.current && moved > kSuspicious;
        device->setCheckState(far ? Qt::Unchecked : Qt::Checked);
        auto* movedItem = new QTableWidgetItem(
            placement.current ? QStringLiteral("%1 %").arg(qRound(moved * 100)) : tr("new"));
        if (far) {
            ++suspicious;
            for (QTableWidgetItem* item : {device, movedItem}) {
                item->setForeground(QColor(0xd0, 0x60, 0x00));
                item->setToolTip(tr("Far from where it is now: more likely another device of the "
                                    "same number in the table than this one. Not ticked."));
            }
        }
        m_devices->setItem(r, 0, device);
        m_devices->setItem(r, 1, partsItem);
        m_devices->setItem(r, 2, new QTableWidgetItem(placement.current ? pointText(*placement.current)
                                                                         : tr("not placed")));
        m_devices->setItem(r, 3, new QTableWidgetItem(pointText(placement.position)));
        m_devices->setItem(r, 4, movedItem);
    }
    m_devices->resizeColumnsToContents();
    m_devices->horizontalHeader()->setStretchLastSection(true);
    connect(m_positions, &QCheckBox::toggled, m_devices, &QWidget::setEnabled);
    // The devices, and the GI on a page of its own.
    auto* tabs = new QTabWidget(this);
    tabs->setObjectName(QStringLiteral("vpxTabs"));
    auto* devicesPage = new QWidget(tabs);
    auto* devicesLayout = new QVBoxLayout(devicesPage);
    devicesLayout->addWidget(m_devices, 1);
    tabs->addTab(devicesPage, tr("Devices"));

    // The table's devices the game has not: created, ticked, on no board yet.
    m_new = vpx::newDevices(*game, m_table);
    if (!m_new.empty()) {
        auto* createPage = new QWidget(tabs);
        auto* createLayout = new QVBoxLayout(createPage);
        auto* createNote = new QLabel(tr("The table's devices the game has nothing of that kind and "
                                         "number for. Each one ticked is created with the table's "
                                         "number, position and the name below (it can be changed "
                                         "here). Its board and port, and a coil's pulse times, stay "
                                         "for you to set: the issues list says what each still "
                                         "needs."),
                                      createPage);
        createNote->setWordWrap(true);
        createLayout->addWidget(createNote);
        auto* kinds = new QHBoxLayout;
        for (const vpx::DeviceKind kind : {vpx::DeviceKind::Switch, vpx::DeviceKind::Coil,
                                           vpx::DeviceKind::Flasher, vpx::DeviceKind::Lamp}) {
            const int count = static_cast<int>(std::count_if(m_new.begin(), m_new.end(), [kind](const vpx::NewDevice& d) {
                return d.device.kind == kind;
            }));
            const QString label = kind == vpx::DeviceKind::Switch    ? tr("Switches (%1)")
                                  : kind == vpx::DeviceKind::Coil    ? tr("Coils (%1)")
                                  : kind == vpx::DeviceKind::Flasher ? tr("Flashers (%1)")
                                                                     : tr("Lamps (%1)");
            auto* box = new QCheckBox(label.arg(count), createPage);
            box->setObjectName(QStringLiteral("vpxCreateKind%1").arg(static_cast<int>(kind)));
            box->setChecked(true);
            box->setEnabled(count > 0);
            connect(box, &QCheckBox::toggled, this, [this, kind](bool on) {
                for (int r = 0; r < m_create->rowCount(); ++r) {
                    if (m_new[static_cast<std::size_t>(r)].device.kind == kind) {
                        m_create->item(r, 0)->setCheckState(on ? Qt::Checked : Qt::Unchecked);
                    }
                }
            });
            m_createKinds.emplace_back(kind, box);
            kinds->addWidget(box);
        }
        kinds->addStretch(1);
        createLayout->addLayout(kinds);
        m_create = new QTableWidget(createPage);
        m_create->setObjectName(QStringLiteral("vpxCreate"));
        m_create->setColumnCount(5);
        m_create->setHorizontalHeaderLabels({tr("Device"), tr("Name"), tr("Parts in the table"),
                                             tr("Found by"), tr("Becomes")});
        m_create->verticalHeader()->setVisible(false);
        m_create->setRowCount(static_cast<int>(m_new.size()));
        for (std::size_t i = 0; i < m_new.size(); ++i) {
            const vpx::NewDevice& created = m_new[i];
            const int r = static_cast<int>(i);
            auto* device = new QTableWidgetItem(QStringLiteral("%1 %2").arg(kindLabel(created.device.kind)).arg(created.device.number));
            device->setFlags((device->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsEditable);
            device->setCheckState(Qt::Checked);
            QStringList parts;
            for (const std::string& part : created.device.parts) {
                parts << fromUtf8(part);
            }
            QString becomes;
            switch (created.component) {
            case model::ComponentKind::MatrixSwitch:
                becomes = tr("a switch of the switch matrix");
                break;
            case model::ComponentKind::MatrixLamp:
                becomes = tr("a lamp of the lamp matrix");
                break;
            case model::ComponentKind::Output:
                becomes = tr("an output (%1) on no board, no maximum pulse time").arg(fromUtf8(created.type));
                break;
            default:
                becomes = tr("a switch on no board");
                break;
            }
            auto readOnly = [](const QString& text) {
                auto* item = new QTableWidgetItem(text);
                item->setFlags(item->flags() & ~Qt::ItemIsEditable);
                return item;
            };
            m_create->setItem(r, 0, device);
            m_create->setItem(r, 1, new QTableWidgetItem(fromUtf8(created.description)));
            m_create->setItem(r, 2, readOnly(parts.join(QStringLiteral(", "))));
            m_create->setItem(r, 3, readOnly(created.device.fromScript ? tr("the script") : tr("the parts' names")));
            m_create->setItem(r, 4, readOnly(becomes));
        }
        m_create->resizeColumnsToContents();
        m_create->horizontalHeader()->setStretchLastSection(true);
        connect(m_create, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
            if (item->column() == 0) {
                updateNotes();
            }
        });
        createLayout->addWidget(m_create, 1);
        tabs->addTab(createPage, tr("Create (%1)").arg(m_new.size()));
    }
    layout->addWidget(tabs, 1);
    auto* ticks = new QHBoxLayout;
    for (const bool all : {true, false}) {
        auto* button = new QPushButton(all ? tr("Tick All") : tr("Tick None"), this);
        connect(button, &QPushButton::clicked, this, [this, all] {
            for (int r = 0; r < m_devices->rowCount(); ++r) {
                m_devices->item(r, 0)->setCheckState(all ? Qt::Checked : Qt::Unchecked);
            }
        });
        connect(m_positions, &QCheckBox::toggled, button, &QWidget::setEnabled);
        ticks->addWidget(button);
    }
    ticks->addStretch(1);
    devicesLayout->addLayout(ticks);

    if (!m_table.gi.empty()) {
        auto* giPage = new QWidget(tabs);
        auto* giLayout = new QVBoxLayout(giPage);
        auto* giNote = new QLabel(tr("The table's GI strings and their bulbs. Each bulb ticked "
                                     "gives its place to a GI LED of the game's string chosen "
                                     "(an LED in the role GI, its number the string): one placed "
                                     "already the bulb nearest to it, the others the bulbs left, "
                                     "in order. Effects (a light of a wide reach) are not ticked."),
                                  giPage);
        giNote->setWordWrap(true);
        giLayout->addWidget(giNote);
        // A string of the game for each of the table's: the script's number, else the first of
        // the game's strings no other takes.
        std::set<int> numbered;
        for (const vpx::GiGroup& group : m_table.gi) {
            if (group.wpc) {
                numbered.insert(*group.wpc + 1);
            }
        }
        std::set<int> gameStrings;
        for (const model::Component& component : game->components()) {
            if (component.kind == model::ComponentKind::Led &&
                model::textField(component.fields, "ledRole") == "gi") {
                gameStrings.insert(static_cast<int>(model::intField(component.fields, "number", 0)));
            }
        }
        auto* strings = new QFormLayout;
        for (std::size_t g = 0; g < m_table.gi.size(); ++g) {
            const vpx::GiGroup& group = m_table.gi[g];
            auto* box = new QComboBox(giPage);
            box->setObjectName(QStringLiteral("vpxGiString%1").arg(g));
            box->addItem(tr("Not taken"), 0);
            for (int n = 1; n <= 5; ++n) {
                box->addItem(tr("GI string %1 (WPC GI %2)").arg(n).arg(n - 1), n);
            }
            int proposed = group.wpc ? *group.wpc + 1 : 0;
            if (!group.wpc) {
                for (const int n : gameStrings) {
                    if (!numbered.count(n)) {
                        proposed = n;
                        numbered.insert(n);
                        break;
                    }
                }
            }
            box->setCurrentIndex(box->findData(proposed));
            const QString name = group.name.empty() ? tr("gi lights in no collection") : fromUtf8(group.name);
            const QString found = group.wpc ? tr("the script switches it as WPC GI %1").arg(*group.wpc)
                                            : tr("no number in the script: a proposal");
            strings->addRow(tr("%1 (%2 bulbs; %3)").arg(name).arg(group.bulbs.size()).arg(found), box);
            m_giStrings.push_back(box);
            connect(box, &QComboBox::currentIndexChanged, this, [this] { updateGi(); });
        }
        giLayout->addLayout(strings);
        m_gi = new QTableWidget(giPage);
        m_gi->setObjectName(QStringLiteral("vpxGi"));
        m_gi->setColumnCount(4);
        m_gi->setHorizontalHeaderLabels({tr("Bulb"), tr("Table string"), tr("GI LED"), tr("In the table")});
        m_gi->verticalHeader()->setVisible(false);
        m_gi->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_gi->setSelectionBehavior(QAbstractItemView::SelectRows);
        for (std::size_t g = 0; g < m_table.gi.size(); ++g) {
            for (std::size_t b = 0; b < m_table.gi[g].bulbs.size(); ++b) {
                m_giRows.emplace_back(g, b);
            }
        }
        m_gi->setRowCount(static_cast<int>(m_giRows.size()));
        for (std::size_t r = 0; r < m_giRows.size(); ++r) {
            const vpx::GiGroup& group = m_table.gi[m_giRows[r].first];
            const vpx::GiBulb& bulb = group.bulbs[m_giRows[r].second];
            QStringList parts;
            for (const std::string& part : bulb.parts) {
                parts << fromUtf8(part);
            }
            auto* item = new QTableWidgetItem(parts.join(QStringLiteral(", ")));
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(bulb.effect ? Qt::Unchecked : Qt::Checked);
            if (bulb.effect) {
                item->setToolTip(tr("A light of a wide reach: more likely an effect than a bulb. "
                                    "Not ticked."));
                item->setForeground(QColor(0xd0, 0x60, 0x00));
            }
            const int row = static_cast<int>(r);
            m_gi->setItem(row, 0, item);
            m_gi->setItem(row, 1, new QTableWidgetItem(group.name.empty() ? QStringLiteral("-") : fromUtf8(group.name)));
            m_gi->setItem(row, 2, new QTableWidgetItem());
            m_gi->setItem(row, 3, new QTableWidgetItem(pointText(bulb.position)));
        }
        connect(m_gi, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
            if (item->column() == 0) {
                updateGi();
            }
        });
        connect(m_positions, &QCheckBox::toggled, m_gi, &QWidget::setEnabled);
        giLayout->addWidget(m_gi, 1);
        m_giNotes = new QLabel(giPage);
        m_giNotes->setObjectName(QStringLiteral("vpxGiNotes"));
        m_giNotes->setWordWrap(true);
        giLayout->addWidget(m_giNotes);
        tabs->addTab(giPage, tr("GI"));
        updateGi();
        m_gi->resizeColumnsToContents();
        m_gi->horizontalHeader()->setStretchLastSection(true);
    }

    // What the table has that the game has not, and the lights without a number.
    const std::vector<vpx::TableDevice> left = vpx::unmatched(*game, m_table);
    QStringList notes;
    notes << tr("%1 of the game's devices found in the table.").arg(m_placements.size());
    if (suspicious > 0) {
        notes << tr("%1 far from where they are now, not ticked.").arg(suspicious);
    }
    (void)left;
    if (!m_table.unassignedLights.empty()) {
        QStringList names;
        for (const std::string& name : m_table.unassignedLights) {
            names << fromUtf8(name);
        }
        notes << tr("Lights of the table without a lamp number (GI, decoration): %1.")
                     .arg(names.join(QStringLiteral(", ")));
    }
    m_noteLines = notes;
    m_notes = new QLabel(this);
    m_notes->setObjectName(QStringLiteral("vpxNotes"));
    m_notes->setWordWrap(true);
    m_notes->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_notes);
    updateNotes();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Take Over"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    resize(880, 620);
}

QCheckBox* VpxTableImportDialog::createKind(vpx::DeviceKind kind) const
{
    for (const auto& [k, box] : m_createKinds) {
        if (k == kind) {
            return box;
        }
    }
    return nullptr;
}

std::vector<vpx::NewDevice> VpxTableImportDialog::devicesToCreate() const
{
    std::vector<vpx::NewDevice> devices;
    for (int r = 0; m_create && r < m_create->rowCount(); ++r) {
        if (m_create->item(r, 0)->checkState() != Qt::Checked) {
            continue;
        }
        vpx::NewDevice created = m_new[static_cast<std::size_t>(r)];
        const QString name = m_create->item(r, 1)->text().trimmed();
        if (!name.isEmpty()) {
            const QByteArray utf8 = name.toUtf8();
            created.description = std::string(utf8.constData(), static_cast<std::size_t>(utf8.size()));
        }
        devices.push_back(std::move(created));
    }
    return devices;
}

void VpxTableImportDialog::updateNotes()
{
    if (!m_notes) {
        return;
    }
    QStringList lines = m_noteLines;
    if (!m_new.empty()) {
        lines.insert(1, tr("%1 of the table's %2 devices the game has not are to be created (on Create).")
                            .arg(devicesToCreate().size())
                            .arg(m_new.size()));
    }
    m_notes->setText(lines.join(QLatin1Char('\n')));
}

QComboBox* VpxTableImportDialog::giString(int group) const
{
    return group >= 0 && group < static_cast<int>(m_giStrings.size()) ? m_giStrings[static_cast<std::size_t>(group)]
                                                                       : nullptr;
}

void VpxTableImportDialog::updateGi()
{
    if (!m_gi) {
        return;
    }
    // The bulbs ticked for each of the game's strings, in the table's order.
    std::map<int, std::vector<std::size_t>> rowsOf;
    for (std::size_t r = 0; r < m_giRows.size(); ++r) {
        const int n = m_giStrings[m_giRows[r].first]->currentData().toInt();
        if (n > 0 && m_gi->item(static_cast<int>(r), 0)->checkState() == Qt::Checked) {
            rowsOf[n].push_back(r);
        }
    }
    m_giPlacements.clear();
    const QSignalBlocker quiet(m_gi);
    for (int r = 0; r < m_gi->rowCount(); ++r) {
        m_gi->item(r, 2)->setText(QString());
    }
    QStringList notes;
    for (const auto& [n, rows] : rowsOf) {
        std::vector<wizard::Point> bulbs;
        for (const std::size_t r : rows) {
            bulbs.push_back(m_table.gi[m_giRows[r].first].bulbs[m_giRows[r].second].position);
        }
        const std::vector<vpx::GiPlacement> placed = vpx::giPlacements(*m_game, n, bulbs);
        int leds = 0;
        for (const model::Component& component : m_game->components()) {
            leds += component.kind == model::ComponentKind::Led &&
                    model::textField(component.fields, "ledRole") == "gi" &&
                    model::intField(component.fields, "number", -1) == n;
        }
        for (const vpx::GiPlacement& placement : placed) {
            const int row = static_cast<int>(rows[placement.bulb]);
            const model::Component* led = m_game->find(placement.componentId);
            m_gi->item(row, 2)->setText(
                led ? tr("GI %1: LED %2, %3")
                          .arg(n)
                          .arg(model::intField(led->fields, "ledNumber") + 1)
                          .arg(fromUtf8(model::textField(led->fields, "description")))
                    : QString());
            m_giPlacements.push_back(placement);
        }
        for (const std::size_t r : rows) {
            if (m_gi->item(static_cast<int>(r), 2)->text().isEmpty()) {
                m_gi->item(static_cast<int>(r), 2)->setText(tr("no GI LED left"));
            }
        }
        if (leds == 0) {
            notes << tr("GI string %1: the game has no GI LED of it; add them with Add GI Run... "
                        "on an LED string.").arg(n);
        } else {
            notes << tr("GI string %1: %2 bulbs, %3 GI LEDs; %4 placed.")
                         .arg(n)
                         .arg(bulbs.size())
                         .arg(leds)
                         .arg(placed.size());
        }
    }
    notes << tr("The order in a string is the table's: drag the bulbs where they are on the "
                "playfield page, under GI.");
    m_giNotes->setText(notes.join(QLatin1Char('\n')));
}

std::string VpxTableImportDialog::picturePath() const
{
    if (m_table.image.empty()) {
        return {};
    }
    const QString target = m_target->currentData().toString();
    if (target == QStringLiteral("-")) {
        return {};
    }
    if (target.isEmpty()) {
        return runtime::kPlayfieldPicture;
    }
    const QByteArray id = target.toUtf8();
    return runtime::variantFilesPrefix(std::string(id.constData(), static_cast<std::size_t>(id.size()))) +
           runtime::kPlayfieldPicture;
}

edit::Command VpxTableImportDialog::command() const
{
    std::vector<edit::Command> commands;
    const std::string picture = picturePath();
    if (!picture.empty()) {
        if (std::optional<std::string> png = playfieldPng(m_table.image)) {
            model::Asset asset;
            asset.bytes = std::make_shared<const std::string>(std::move(*png));
            commands.push_back(edit::setAsset(*m_game, picture, std::move(asset)));
        }
        // And the playfield from below, with its holes and inserts, for placing the boards.
        if (std::optional<std::string> underside = undersidePng(m_table)) {
            model::Asset asset;
            asset.bytes = std::make_shared<const std::string>(std::move(*underside));
            commands.push_back(edit::setAsset(*m_game, vpx::undersidePicture(picture), std::move(asset)));
        }
    }
    if (m_positions->isChecked()) {
        for (int r = 0; r < m_devices->rowCount(); ++r) {
            const QTableWidgetItem* item = m_devices->item(r, 0);
            if (!item || item->checkState() != Qt::Checked) {
                continue;
            }
            const vpx::Placement& placement = m_placements[static_cast<std::size_t>(item->data(kRowRole).toInt())];
            commands.push_back(edit::setField(*m_game, placement.componentId, "playfield",
                                              wizard::positionToValue(placement.position)));
        }
        for (const vpx::GiPlacement& placement : m_giPlacements) {
            commands.push_back(edit::setField(*m_game, placement.componentId, "playfield",
                                              wizard::positionToValue(placement.position)));
        }
    }
    // The devices of the table the game has not, ticked: created, on no board yet.
    if (const std::vector<vpx::NewDevice> created = devicesToCreate(); !created.empty()) {
        commands.push_back(vpx::createDevices(*m_game, created));
    }
    if (commands.empty()) {
        return {};
    }
    return edit::combine(text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                         "Playfield from a VPX table")),
                         std::move(commands));
}

std::optional<std::string> playfieldPng(const std::filesystem::path& file)
{
    QImage image(fromUtf8(io::utf8FromPath(file)));
    if (image.isNull()) {
        return std::nullopt;
    }
    if (image.height() > kMaxPictureHeight) {
        image = image.scaledToHeight(kMaxPictureHeight, Qt::SmoothTransformation);
    }
    // No alpha: VPX's playfield pictures have one for the holes, which are black here, as ppuc
    // draws the picture on black.
    if (image.hasAlphaChannel()) {
        QImage flat(image.size(), QImage::Format_RGB32);
        flat.fill(Qt::black);
        QPainter painter(&flat);
        painter.drawImage(0, 0, image);
        painter.end();
        image = std::move(flat);
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "PNG")) {
        return std::nullopt;
    }
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

QColor plywoodColor()
{
    return {0xc9, 0xa8, 0x72};
}

std::optional<std::string> undersidePng(const vpx::UnpackedTable& table)
{
    QImage art(fromUtf8(io::utf8FromPath(table.image)));
    if (art.isNull()) {
        return std::nullopt;
    }
    if (art.height() > kMaxPictureHeight) {
        art = art.scaledToHeight(kMaxPictureHeight, Qt::SmoothTransformation);
    }
    QImage under(art.size(), QImage::Format_RGB32);
    under.fill(plywoodColor());
    // The holes: where the picture lets the ball (or a scoop, a ramp's entry) through.
    if (art.hasAlphaChannel()) {
        const QImage alpha = art.convertToFormat(QImage::Format_ARGB32);
        const QRgb hole = qRgb(0x1c, 0x1c, 0x1c);
        for (int y = 0; y < alpha.height(); ++y) {
            const auto* from = reinterpret_cast<const QRgb*>(alpha.constScanLine(y));
            auto* to = reinterpret_cast<QRgb*>(under.scanLine(y));
            for (int x = 0; x < alpha.width(); ++x) {
                if (qAlpha(from[x]) < 128) {
                    to[x] = hole;
                }
            }
        }
    }
    QPainter painter(&under);
    painter.setRenderHint(QPainter::Antialiasing);
    // The kickers' holes.
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x1c, 0x1c, 0x1c));
    for (const vpx::UnpackedTable::Hole& hole : table.holes) {
        const double r = hole.radius * under.width();
        painter.drawEllipse(QPointF(hole.centre.x * under.width(), (1.0 - hole.centre.y) * under.height()), r, r);
    }
    // The inserts, over the holes their plastic fills.
    painter.setPen(QPen(QColor(0x6a, 0x52, 0x2a), std::max(1.0, under.width() / 400.0)));
    painter.setBrush(QColor(0xf4, 0xf0, 0xe2));
    for (const std::vector<wizard::Point>& insert : table.inserts) {
        QPolygonF outline;
        for (const wizard::Point& point : insert) {
            outline << QPointF(point.x * under.width(), (1.0 - point.y) * under.height());
        }
        painter.drawPolygon(outline);
    }
    painter.end();
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    if (!under.save(&buffer, "PNG")) {
        return std::nullopt;
    }
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

std::optional<vpx::UnpackedTable> chooseAndReadTable(QWidget* parent, QString* tableFile)
{
    QSettings settings;
    const QString key = QStringLiteral("playfield/lastVpxFolder");
    const QString file = QFileDialog::getOpenFileName(
        parent, VpxTableImportDialog::tr("Choose a VPX Table"), settings.value(key).toString(),
        VpxTableImportDialog::tr("Visual Pinball X tables (*.vpx);;All files (*)"));
    if (file.isEmpty()) {
        return std::nullopt;
    }
    settings.setValue(key, QFileInfo(file).absolutePath());
    if (tableFile) {
        *tableFile = file;
    }
    return readTableFile(parent, file);
}

std::optional<vpx::UnpackedTable> readTableFile(QWidget* parent, const QString& file)
{
    const QString program = findVpx(loadRunSettings());
    if (program.isEmpty() || !isRunnable(program)) {
        tell(parent, VpxTableImportDialog::tr("No Visual Pinball X"),
             VpxTableImportDialog::tr("Visual Pinball X unpacks the table, and none was found. "
                                      "Choose it under Settings -> Run."));
        return std::nullopt;
    }
    QTemporaryDir work;
    if (!work.isValid() || !QDir(work.path()).mkpath(QStringLiteral("prefs")) ||
        !QDir(work.path()).mkpath(QStringLiteral("unpacked"))) {
        tell(parent, VpxTableImportDialog::tr("Cannot Unpack"),
             VpxTableImportDialog::tr("No temporary folder for the table."));
        return std::nullopt;
    }
    const QString unpacked = work.filePath(QStringLiteral("unpacked"));

    // VPX's -Convert writes the table into a folder that exists: table.json, parts/, images/.
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    QProgressDialog progress(VpxTableImportDialog::tr("Visual Pinball X unpacks %1...")
                                 .arg(QFileInfo(file).fileName()),
                             VpxTableImportDialog::tr("Cancel"), 0, 0, parent);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(300);
    QEventLoop loop;
    QObject::connect(&process, &QProcess::finished, &loop, &QEventLoop::quit);
    QObject::connect(&process, &QProcess::errorOccurred, &loop, &QEventLoop::quit);
    QObject::connect(&progress, &QProgressDialog::canceled, &loop, &QEventLoop::quit);
    process.start(program, {QStringLiteral("-PrefPath"), work.filePath(QStringLiteral("prefs")),
                            QStringLiteral("-Convert"), file, unpacked});
    if (process.state() != QProcess::NotRunning) {
        loop.exec();
    }
    if (progress.wasCanceled()) {
        process.kill();
        process.waitForFinished(3000);
        return std::nullopt;
    }
    progress.reset();
    const bool ok = process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0 &&
                    QFileInfo::exists(QDir(unpacked).filePath(QStringLiteral("table.json")));
    if (!ok) {
        QString log = QString::fromLocal8Bit(process.readAll()).trimmed();
        if (log.size() > 2000) {
            log = QStringLiteral("...") + log.right(2000);
        }
        tell(parent, VpxTableImportDialog::tr("Cannot Unpack"),
             VpxTableImportDialog::tr("Visual Pinball X could not unpack %1.\n\n%2")
                 .arg(QFileInfo(file).fileName(), log));
        return std::nullopt;
    }
    text::Message error;
    const QByteArray folder = unpacked.toUtf8();
    std::optional<vpx::UnpackedTable> table = vpx::readUnpackedTable(
        io::pathFromUtf8(std::string(folder.constData(), static_cast<std::size_t>(folder.size()))),
        &error);
    if (!table) {
        tell(parent, VpxTableImportDialog::tr("Cannot Read the Table"),
             fromUtf8(text::render(error)));
        return std::nullopt;
    }
    // The picture is read before the folder goes: kept as bytes beside a copy of its path.
    if (!table->image.empty()) {
        static QTemporaryDir pictures;
        const QString copy = pictures.filePath(QFileInfo(fromUtf8(io::utf8FromPath(table->image))).fileName());
        QFile::remove(copy);
        if (pictures.isValid() && QFile::copy(fromUtf8(io::utf8FromPath(table->image)), copy)) {
            const QByteArray path = copy.toUtf8();
            table->image = io::pathFromUtf8(std::string(path.constData(), static_cast<std::size_t>(path.size())));
        } else {
            table->image.clear();
        }
    }
    return table;
}

std::optional<std::filesystem::path> tableFieldPath(const model::Component& component)
{
    return project::tableFile(model::textField(component.fields, "vpxTable"),
                              MainWindow::currentProjectPath());
}

std::string tableFieldValue(const std::filesystem::path& file)
{
    return project::tableValue(file, MainWindow::currentProjectPath());
}

std::optional<std::filesystem::path> knownTable(const model::Game& game, const std::string& variantId)
{
    auto onDisk = [](const std::optional<std::filesystem::path>& path) -> std::optional<std::filesystem::path> {
        std::error_code code;
        return path && std::filesystem::is_regular_file(*path, code) ? path : std::nullopt;
    };
    if (!variantId.empty()) {
        if (const model::Component* variant = game.find(variantId)) {
            if (std::optional<std::filesystem::path> own = onDisk(tableFieldPath(*variant))) {
                return own;
            }
        }
    }
    // A variant's table: <Table>.vpx at the top of its files, kept in its table folder.
    auto tableOf = [&game](const std::string& id) -> std::optional<std::filesystem::path> {
        const std::string prefix = runtime::variantFilesPrefix(id);
        for (const model::Asset& asset : game.assets()) {
            if (asset.path.rfind(prefix, 0) != 0) {
                continue;
            }
            const std::string name = asset.path.substr(prefix.size());
            std::string lower = name;
            std::transform(lower.begin(), lower.end(), lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            std::error_code code;
            if (name.find('/') == std::string::npos && lower.size() > 4 &&
                lower.compare(lower.size() - 4, 4, ".vpx") == 0 && !asset.sourceFile.empty() &&
                std::filesystem::is_regular_file(asset.sourceFile, code)) {
                return asset.sourceFile;
            }
        }
        return std::nullopt;
    };
    if (!variantId.empty()) {
        if (std::optional<std::filesystem::path> own = tableOf(variantId)) {
            return own;
        }
    }
    if (std::optional<std::filesystem::path> machine = onDisk(tableFieldPath(game.game()))) {
        return machine;
    }
    if (!variantId.empty()) {
        return std::nullopt;
    }
    // The machine's playfield: the table of a variant that shows it, one without a playfield
    // picture of its own.
    for (const model::Component* variant : runtime::variants(game)) {
        const std::string own = runtime::variantFilesPrefix(variant->id) + runtime::kPlayfieldPicture;
        const bool ownPicture = std::any_of(game.assets().begin(), game.assets().end(),
                                            [&own](const model::Asset& a) { return a.path == own; });
        if (!ownPicture) {
            if (std::optional<std::filesystem::path> table = tableOf(variant->id)) {
                return table;
            }
        }
    }
    return std::nullopt;
}

bool importVpxTable(const model::Game* game, const std::function<void(edit::Command)>& handler,
                    QWidget* parent, const std::string& variantId, std::string* picture,
                    const std::optional<std::filesystem::path>& known)
{
    QString tableFile;
    std::optional<vpx::UnpackedTable> table;
    if (known) {
        tableFile = fromUtf8(io::utf8FromPath(*known));
        table = readTableFile(parent, tableFile);
    } else {
        table = chooseAndReadTable(parent, &tableFile);
    }
    if (!table) {
        return false;
    }
    if (table->devices.empty() && table->image.empty() && table->gi.empty()) {
        tell(parent, VpxTableImportDialog::tr("Nothing to Take"),
             VpxTableImportDialog::tr("The table has neither a playfield picture nor parts with "
                                      "switch, lamp or coil numbers."));
        return false;
    }
    VpxTableImportDialog dialog(game, std::move(*table), tableFile, parent, variantId);
    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }
    edit::Command command = dialog.command();
    if (command.isEmpty()) {
        return false;
    }
    if (picture) {
        *picture = dialog.picturePath();
    }
    if (handler) {
        handler(std::move(command));
    }
    return true;
}

} // namespace ppucconfig::app
