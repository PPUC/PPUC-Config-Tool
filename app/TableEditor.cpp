#include "TableEditor.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QScrollBar>
#include <QShortcut>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QVBoxLayout>

#include <map>
#include <memory>
#include <set>

#include "ColorEdit.h"
#include "ComponentEditor.h"
#include "FieldWidgets.h"
#include "LedEffectPreview.h"
#include "Translations.h"

namespace ppucconfig::app {

using model::Component;
using model::ComponentKind;
using model::FieldSpec;
using model::FieldType;
using value::Value;

namespace {

constexpr int kIdRole = Qt::UserRole + 1;
// A number to sort by, where the text is not one.
constexpr int kSortRole = Qt::UserRole + 2;

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

bool isCheck(const FieldSpec& spec)
{
    return spec.type == FieldType::Flag || spec.type == FieldType::Boolean;
}

// A check box's state as the field stores it, as the form does.
std::optional<Value> checkValue(const FieldSpec& spec, bool checked)
{
    if (spec.key == "enabled") {
        // Taking part is the default and is not written.
        return checked ? std::nullopt : std::optional<Value>(Value::boolean(false));
    }
    if (spec.type == FieldType::Boolean || checked) {
        return Value::boolean(checked);
    }
    return std::nullopt;
}

bool checkState(const FieldSpec& spec, const Value* value)
{
    return value ? value->toBool().value_or(false) : spec.key == "enabled";
}

// Sorts by kSortRole when an item has it: numbers as numbers.
class TableItem : public QTableWidgetItem {
public:
    using QTableWidgetItem::QTableWidgetItem;

    bool operator<(const QTableWidgetItem& other) const override
    {
        const QVariant mine = data(kSortRole);
        const QVariant theirs = other.data(kSortRole);
        if (mine.isValid() && theirs.isValid()) {
            return mine.toDouble() < theirs.toDouble();
        }
        return QString::localeAwareCompare(text(), other.text()) < 0;
    }
};

} // namespace

// Edits a cell with the form's widget for the field. The value is set when the editor is done
// (Return, another cell), in all selected rows when the cell's row is one of them.
class FieldDelegate : public QStyledItemDelegate {
public:
    explicit FieldDelegate(TableEditor* table)
        : QStyledItemDelegate(table)
        , m_table(table)
    {
    }

    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&,
                          const QModelIndex& index) const override
    {
        const int column = index.column();
        if (!m_table->m_game || !m_table->isEditable(column)) {
            return nullptr;
        }
        const FieldSpec& spec = *m_table->m_columns[static_cast<std::size_t>(column)].spec;
        if (isCheck(spec) || spec.type == FieldType::Color) {
            return nullptr;
        }
        const Component* component = m_table->m_game->find(m_table->idOfRow(index.row()));
        if (!component) {
            return nullptr;
        }
        auto pending = std::make_shared<std::optional<std::optional<Value>>>();
        QWidget* editor = createFieldWidget(*m_table->m_game, spec, *component,
                                            model::fieldAt(component->fields, spec.key), parent,
                                            [pending](std::optional<Value> value) {
                                                *pending = std::move(value);
                                            });
        editor->setAutoFillBackground(true);
        m_pending[editor] = pending;
        QObject::connect(editor, &QObject::destroyed, this,
                         [this, editor] { m_pending.erase(editor); });
        // A list is done once something is chosen.
        if (auto* box = qobject_cast<QComboBox*>(editor)) {
            QObject::connect(box, &QComboBox::activated, this, [this, box] {
                Q_EMIT const_cast<FieldDelegate*>(this)->commitData(box);
                Q_EMIT const_cast<FieldDelegate*>(this)->closeEditor(box);
            });
        }
        return editor;
    }

    void setEditorData(QWidget*, const QModelIndex&) const override
    {
        // Filled from the component when it was made.
    }

    void setModelData(QWidget* editor, QAbstractItemModel*, const QModelIndex& index) const override
    {
        const auto found = m_pending.find(editor);
        if (found == m_pending.end() || !found->second->has_value()) {
            return;
        }
        std::optional<Value> value = std::move(**found->second);
        found->second->reset();
        const int row = index.row();
        const int column = index.column();
        // After the editor is closed: the edit rebuilds the table.
        QMetaObject::invokeMethod(
            m_table, [table = m_table, row, column, value] { table->setField(row, column, value); },
            Qt::QueuedConnection);
    }

private:
    TableEditor* m_table;
    mutable std::map<QWidget*, std::shared_ptr<std::optional<std::optional<Value>>>> m_pending;
};

TableEditor::TableEditor(QWidget* parent)
    : QWidget(parent)
    , m_title(new QLabel(this))
    , m_table(new QTableWidget(this))
{
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(m_title);
    auto* help = new QLabel(tr("Select rows and right-click to set a field of all of them, to "
                               "copy, renumber or delete them. A cell edited in a selected row "
                               "is set in all selected rows."),
                            this);
    help->setWordWrap(true);
    help->setEnabled(false);
    layout->addWidget(help);
    layout->addWidget(m_table, 1);
    // The LED effects' table plays the current row's effect below it.
    m_preview = new LedEffectPreview(this);
    m_preview->hide();
    layout->addWidget(m_preview);

    m_table->setObjectName(QStringLiteral("componentTable"));
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed |
                             QAbstractItemView::AnyKeyPressed);
    m_table->setItemDelegate(new FieldDelegate(this));
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->verticalHeader()->hide();
    m_table->horizontalHeader()->setSectionsMovable(true);
    m_table->setSortingEnabled(true);
    m_table->setWordWrap(false);

    connect(m_table, &QTableWidget::customContextMenuRequested, this, &TableEditor::showMenu);
    connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (m_filling || !item) {
            return;
        }
        const int column = item->column();
        const FieldSpec* spec = m_columns[static_cast<std::size_t>(column)].spec;
        if (!spec || !isCheck(*spec)) {
            return;
        }
        const bool checked = item->checkState() == Qt::Checked;
        const int row = item->row();
        QMetaObject::invokeMethod(
            this, [this, row, column, value = checkValue(*spec, checked)] {
                setField(row, column, value);
            },
            Qt::QueuedConnection);
    });
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int column) {
        const FieldSpec* spec = column >= 0 && column < static_cast<int>(m_columns.size())
                                    ? m_columns[static_cast<std::size_t>(column)].spec
                                    : nullptr;
        if (spec && spec->type == FieldType::Color) {
            pickColor(row, column);
        } else if (!isEditable(column)) {
            const std::string id = idOfRow(row);
            if (!id.empty()) {
                Q_EMIT openRequested(id);
            }
        }
    });
    auto* remove = new QShortcut(QKeySequence::Delete, m_table, nullptr, nullptr,
                                 Qt::WidgetShortcut);
    connect(remove, &QShortcut::activated, this, [this] {
        const std::vector<std::string> ids = selectedIds();
        if (!ids.empty()) {
            Q_EMIT deleteRequested(ids);
        }
    });
}

void TableEditor::setEditHandler(std::function<void(edit::Command)> handler)
{
    m_handler = std::move(handler);
}

const std::vector<ComponentKind>& TableEditor::tableKinds()
{
    static const std::vector<ComponentKind> kinds = {
        ComponentKind::Board,        ComponentKind::Switch,      ComponentKind::Output,
        ComponentKind::PwmEffect,    ComponentKind::LedString,   ComponentKind::Led,
        ComponentKind::LedEffect,    ComponentKind::SwitchMatrix, ComponentKind::MatrixSwitch,
        ComponentKind::LampMatrix,   ComponentKind::MatrixLamp,  ComponentKind::DipSwitch,
        ComponentKind::Rule,         ComponentKind::Slide,
    };
    return kinds;
}

QString TableEditor::tableTitle(ComponentKind kind)
{
    switch (kind) {
    case ComponentKind::Board:
        return tr("Boards");
    case ComponentKind::Switch:
        return tr("Switches");
    case ComponentKind::Output:
        return tr("Outputs");
    case ComponentKind::PwmEffect:
        return tr("Output Effects");
    case ComponentKind::LedString:
        return tr("LED Strings");
    case ComponentKind::Led:
        return tr("LEDs");
    case ComponentKind::LedEffect:
        return tr("LED Effects");
    case ComponentKind::SwitchMatrix:
        return tr("Switch Matrices");
    case ComponentKind::MatrixSwitch:
        return tr("Matrix Switches");
    case ComponentKind::LampMatrix:
        return tr("Lamp Matrices");
    case ComponentKind::MatrixLamp:
        return tr("Matrix Lamps");
    case ComponentKind::DipSwitch:
        return tr("DIP Switches");
    case ComponentKind::Rule:
        return tr("Rules");
    case ComponentKind::Slide:
        return tr("Slides");
    case ComponentKind::Variant:
        return tr("Variants");
    case ComponentKind::Game:
        break;
    }
    return ComponentEditor::kindTitle(kind);
}

void TableEditor::show(const model::Game* game, ComponentKind kind)
{
    const bool sameKind = m_game && kind == m_kind;
    const std::vector<std::string> selected = sameKind ? selectedIds() : std::vector<std::string>();
    const std::string current = sameKind ? idOfRow(m_table->currentRow()) : std::string();
    const int currentColumn = m_table->currentColumn();
    const int scroll = m_table->verticalScrollBar()->value();
    const int sortColumn = m_table->horizontalHeader()->sortIndicatorSection();
    const Qt::SortOrder sortOrder = m_table->horizontalHeader()->sortIndicatorOrder();

    m_game = game;
    m_kind = kind;
    rebuild();
    // The preview follows the current row, whichever it is when it asks.
    m_preview->setVisible(kind == ComponentKind::LedEffect);
    m_preview->setSource(kind == ComponentKind::LedEffect
                             ? std::function<std::optional<LedEffectRun>()>([this] {
                                   const std::string id = idOfRow(m_table->currentRow());
                                   return m_game && !id.empty() ? ledEffectRun(*m_game, id)
                                                                : std::optional<LedEffectRun>();
                               })
                             : std::function<std::optional<LedEffectRun>()>());

    if (sameKind) {
        if (sortColumn >= 0 && sortColumn < m_table->columnCount()) {
            m_table->sortItems(sortColumn, sortOrder);
        }
        selectIds(selected);
        for (int row = 0; row < m_table->rowCount(); ++row) {
            if (idOfRow(row) == current && currentColumn >= 0) {
                m_table->setCurrentCell(row, currentColumn, QItemSelectionModel::NoUpdate);
            }
        }
        m_table->verticalScrollBar()->setValue(scroll);
    }
}

void TableEditor::rebuild()
{
    m_filling = true;
    m_table->setSortingEnabled(false);
    m_table->clear();
    m_columns.clear();
    if (!m_game) {
        m_table->setRowCount(0);
        m_table->setColumnCount(0);
        m_filling = false;
        return;
    }

    const std::string_view parentKey = model::kindInfo(m_kind).parentKey;
    bool parentIsField = parentKey.empty();
    for (const FieldSpec& spec : model::fieldsOf(m_kind)) {
        if (!spec.page.empty()) {
            continue;
        }
        parentIsField = parentIsField || spec.key == parentKey;
    }
    if (!parentIsField) {
        m_columns.push_back({nullptr, tr("Belongs to")});
    }
    for (const FieldSpec& spec : model::fieldsOf(m_kind)) {
        if (spec.page.empty()) {
            m_columns.push_back(
                {&spec, ComponentEditor::fieldLabel(m_kind, std::string(spec.key))});
        }
    }

    const std::vector<const Component*> components = m_game->ofKind(m_kind);
    m_title->setText(QStringLiteral("<b>%1</b> (%2)")
                         .arg(tableTitle(m_kind).toHtmlEscaped())
                         .arg(components.size()));
    m_table->setColumnCount(static_cast<int>(m_columns.size()));
    m_table->setRowCount(static_cast<int>(components.size()));
    QStringList headers;
    for (const Column& column : m_columns) {
        headers << column.title;
    }
    m_table->setHorizontalHeaderLabels(headers);

    for (int row = 0; row < static_cast<int>(components.size()); ++row) {
        const Component& component = *components[static_cast<std::size_t>(row)];
        for (int column = 0; column < static_cast<int>(m_columns.size()); ++column) {
            const FieldSpec* spec = m_columns[static_cast<std::size_t>(column)].spec;
            auto* item = new TableItem;
            item->setData(kIdRole, fromUtf8(component.id));
            if (!spec) {
                const Value* parent = component.fields.find(parentKey);
                const Component* owner = parent && parent->isString() ? m_game->find(parent->text())
                                                                      : nullptr;
                item->setText(owner ? ComponentEditor::componentLabel(*owner) : QString());
                item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            } else {
                const Value* value = model::fieldAt(component.fields, spec->key);
                if (isCheck(*spec)) {
                    item->setFlags((item->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsEditable);
                    const bool checked = checkState(*spec, value);
                    item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
                    item->setData(kSortRole, checked ? 1 : 0);
                } else {
                    const QString text = fieldText(*m_game, *spec, component, value);
                    item->setText(text);
                    if (spec->type == FieldType::Integer || spec->type == FieldType::Port) {
                        if (value && value->toInteger()) {
                            item->setData(kSortRole,
                                          static_cast<qlonglong>(*value->toInteger()));
                        }
                    } else if (spec->type == FieldType::Color) {
                        item->setIcon(ColorEdit::swatch(text));
                        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
                        item->setToolTip(tr("Double-click to pick a color"));
                    }
                    if (!isEditable(column)) {
                        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
                    }
                }
            }
            m_table->setItem(row, column, item);
        }
    }
    m_table->setSortingEnabled(true);
    m_table->resizeColumnsToContents();
    for (int column = 0; column < m_table->columnCount(); ++column) {
        m_table->setColumnWidth(column, std::min(m_table->columnWidth(column), 260));
    }
    m_filling = false;
}

void TableEditor::setIssues(const std::vector<validate::Issue>& issues)
{
    std::map<std::string, QStringList> byId;
    std::set<std::string> errors;
    for (const validate::Issue& issue : issues) {
        byId[issue.componentId] << translated(issue.text, issue.message);
        if (issue.severity == validate::Severity::Error) {
            errors.insert(issue.componentId);
        }
    }
    m_filling = true;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const std::string id = idOfRow(row);
        const auto found = byId.find(id);
        for (int column = 0; column < m_table->columnCount(); ++column) {
            QTableWidgetItem* item = m_table->item(row, column);
            if (!item) {
                continue;
            }
            item->setForeground(errors.count(id) ? QBrush(QColor(0xb0, 0x20, 0x20)) : QBrush());
            if (column == 0) {
                item->setToolTip(found == byId.end() ? QString()
                                                     : found->second.join(QLatin1Char('\n')));
            }
        }
    }
    m_filling = false;
}

std::vector<std::string> TableEditor::selectedIds() const
{
    std::vector<std::string> ids;
    if (!m_table->selectionModel()) {
        return ids;
    }
    QModelIndexList rows = m_table->selectionModel()->selectedRows();
    std::sort(rows.begin(), rows.end(),
              [](const QModelIndex& a, const QModelIndex& b) { return a.row() < b.row(); });
    for (const QModelIndex& index : rows) {
        const std::string id = idOfRow(index.row());
        if (!id.empty()) {
            ids.push_back(id);
        }
    }
    return ids;
}

void TableEditor::selectIds(const std::vector<std::string>& ids)
{
    const std::set<std::string> wanted(ids.begin(), ids.end());
    m_table->clearSelection();
    QItemSelection selection;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        if (wanted.count(idOfRow(row))) {
            selection.select(m_table->model()->index(row, 0),
                             m_table->model()->index(row, m_table->columnCount() - 1));
        }
    }
    m_table->selectionModel()->select(selection, QItemSelectionModel::Select);
}

int TableEditor::columnOf(const std::string& key) const
{
    for (std::size_t i = 0; i < m_columns.size(); ++i) {
        if (m_columns[i].spec && m_columns[i].spec->key == key) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::string TableEditor::idOfRow(int row) const
{
    const QTableWidgetItem* item = row >= 0 ? m_table->item(row, 0) : nullptr;
    return item ? toUtf8(item->data(kIdRole).toString()) : std::string();
}

bool TableEditor::isEditable(int column) const
{
    if (column < 0 || column >= static_cast<int>(m_columns.size())) {
        return false;
    }
    const FieldSpec* spec = m_columns[static_cast<std::size_t>(column)].spec;
    // A list of references is chosen from in the form, where they are listed.
    return spec && spec->type != FieldType::ReferenceList && !spec->custom;
}

void TableEditor::setField(int row, int column, std::optional<Value> value)
{
    if (!m_game || !isEditable(column)) {
        return;
    }
    const std::string id = idOfRow(row);
    if (id.empty()) {
        return;
    }
    std::vector<std::string> ids = selectedIds();
    if (std::find(ids.begin(), ids.end(), id) == ids.end()) {
        ids = {id};
    }
    const FieldSpec& spec = *m_columns[static_cast<std::size_t>(column)].spec;
    emitEdit(edit::setFieldOfAll(*m_game, ids, spec.key, std::move(value)));
}

void TableEditor::setFieldOfSelected(int column)
{
    const std::vector<std::string> ids = selectedIds();
    if (!m_game || ids.empty() || !isEditable(column)) {
        return;
    }
    const FieldSpec& spec = *m_columns[static_cast<std::size_t>(column)].spec;
    const Component* first = m_game->find(ids.front());
    if (!first) {
        return;
    }
    // The dialog starts from the first selected row's value; OK sets what it shows in all.
    const Value* current = model::fieldAt(first->fields, spec.key);
    auto chosen = std::make_shared<std::optional<Value>>(
        current ? std::optional<Value>(*current) : std::nullopt);
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("setFieldDialog"));
    dialog.setWindowTitle(tr("Set %1").arg(m_columns[static_cast<std::size_t>(column)].title));
    auto* layout = new QFormLayout(&dialog);
    layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    QWidget* widget = createFieldWidget(*m_game, spec, *first, current, &dialog,
                                        [chosen](std::optional<Value> value) {
                                            *chosen = std::move(value);
                                        });
    widget->setObjectName(QStringLiteral("value"));
    layout->addRow(new QLabel(tr("%1 of %n selected:", nullptr, static_cast<int>(ids.size()))
                                  .arg(m_columns[static_cast<std::size_t>(column)].title),
                              &dialog));
    layout->addRow(widget);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    emitEdit(edit::setFieldOfAll(*m_game, ids, spec.key, *chosen));
}

void TableEditor::renumberSelected()
{
    const std::vector<std::string> ids = selectedIds();
    if (!m_game || ids.empty()) {
        return;
    }
    const Component* first = m_game->find(ids.front());
    bool ok = false;
    const int start = QInputDialog::getInt(
        this, tr("Renumber"), tr("First number, in the order of the table:"),
        first ? static_cast<int>(model::intField(first->fields, "number")) : 1, 0, 65535, 1, &ok);
    if (!ok) {
        return;
    }
    const int step = QInputDialog::getInt(this, tr("Renumber"), tr("Step:"), 1, 1, 1000, 1, &ok);
    if (!ok) {
        return;
    }
    emitEdit(edit::renumber(*m_game, ids, start, step));
}

bool TableEditor::shiftSelected(int64_t by)
{
    if (!m_game) {
        return false;
    }
    text::Message error;
    edit::Command command = edit::shiftLedPositions(*m_game, selectedIds(), by, nullptr, &error);
    if (command.isEmpty()) {
        if (!error.empty()) {
            auto* box = new QMessageBox(QMessageBox::Warning, tr("Cannot Shift"), translated(error),
                                        QMessageBox::Ok, this);
            box->setAttribute(Qt::WA_DeleteOnClose);
            box->open();
        }
        return false;
    }
    emitEdit(std::move(command));
    return true;
}

std::vector<std::pair<QString, int>> TableEditor::ledKinds() const
{
    std::vector<std::string> ids = selectedIds();
    if (ids.size() < 2 && m_game) {
        ids.clear();
        for (const Component* led : m_game->ofKind(ComponentKind::Led)) {
            ids.push_back(led->id);
        }
    }
    std::map<QString, int> counts;
    int without = 0;
    for (const std::string& id : ids) {
        const Component* led = m_game ? m_game->find(id) : nullptr;
        if (!led || led->kind != ComponentKind::Led) {
            continue;
        }
        const QString kind = fromUtf8(model::textField(led->fields, "ledKind")).trimmed();
        if (kind.isEmpty()) {
            ++without;
        } else {
            ++counts[kind];
        }
    }
    std::vector<std::pair<QString, int>> result(counts.begin(), counts.end());
    result.emplace_back(tr("No kind"), without);
    return result;
}

void TableEditor::showLedKinds()
{
    const std::vector<std::pair<QString, int>> kinds = ledKinds();
    QDialog dialog(this);
    dialog.setWindowTitle(tr("LEDs per Kind"));
    auto* layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(selectedIds().size() < 2
                                     ? tr("All LEDs of the game, per kind: what to buy.")
                                     : tr("The selected LEDs, per kind."),
                                 &dialog));
    auto* table = new QTableWidget(static_cast<int>(kinds.size()) + 1, 2, &dialog);
    table->setHorizontalHeaderLabels({tr("Kind"), tr("LEDs")});
    table->verticalHeader()->hide();
    table->horizontalHeader()->setStretchLastSection(true);
    int total = 0;
    for (int row = 0; row < static_cast<int>(kinds.size()); ++row) {
        table->setItem(row, 0, new QTableWidgetItem(kinds[static_cast<std::size_t>(row)].first));
        table->setItem(row, 1, new QTableWidgetItem(QString::number(kinds[static_cast<std::size_t>(row)].second)));
        total += kinds[static_cast<std::size_t>(row)].second;
    }
    auto* totalName = new QTableWidgetItem(tr("Total"));
    QFont bold = totalName->font();
    bold.setBold(true);
    totalName->setFont(bold);
    auto* totalCount = new QTableWidgetItem(QString::number(total));
    totalCount->setFont(bold);
    table->setItem(static_cast<int>(kinds.size()), 0, totalName);
    table->setItem(static_cast<int>(kinds.size()), 1, totalCount);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(table);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.resize(360, 360);
    dialog.exec();
}

void TableEditor::pickColor(int row, int column)
{
    const std::string id = idOfRow(row);
    const Component* component = m_game ? m_game->find(id) : nullptr;
    if (!component) {
        return;
    }
    const FieldSpec& spec = *m_columns[static_cast<std::size_t>(column)].spec;
    ColorEdit picker;
    picker.setColor(fieldText(*m_game, spec, *component,
                              model::fieldAt(component->fields, spec.key)));
    std::optional<QString> chosen;
    connect(&picker, &ColorEdit::colorEdited, &picker,
            [&chosen](const QString& text) { chosen = text; });
    picker.pick();
    if (chosen) {
        setField(row, column, Value::string(toUtf8(*chosen)));
    }
}

void TableEditor::showMenu(const QPoint& position)
{
    if (!m_game) {
        return;
    }
    const QModelIndex index = m_table->indexAt(position);
    std::vector<std::string> ids = selectedIds();
    if (index.isValid() &&
        std::find(ids.begin(), ids.end(), idOfRow(index.row())) == ids.end()) {
        m_table->selectRow(index.row());
        ids = selectedIds();
    }
    if (ids.empty()) {
        return;
    }
    QMenu menu(this);
    const int column = index.isValid() ? index.column() : -1;
    if (isEditable(column)) {
        menu.addAction(tr("Set %1 of %n Selected...", nullptr, static_cast<int>(ids.size()))
                           .arg(m_columns[static_cast<std::size_t>(column)].title),
                       this, [this, column] { setFieldOfSelected(column); });
    }
    if (ids.size() == 1) {
        menu.addAction(tr("Open in Form"), this, [this, id = ids.front()] {
            Q_EMIT openRequested(id);
        });
    }
    menu.addSeparator();
    menu.addAction(tr("Copy"), this, [this, ids] { Q_EMIT copyRequested(ids); });
    menu.addAction(tr("Paste"), this, [this] { Q_EMIT pasteRequested(); });
    if (edit::canDuplicate(m_kind)) {
        menu.addAction(tr("Duplicate"), this, [this, ids] { Q_EMIT duplicateRequested(ids); });
    }
    if (model::fieldSpec(m_kind, "number")) {
        menu.addAction(tr("Renumber..."), this, &TableEditor::renumberSelected);
    }
    if (m_kind == ComponentKind::Led) {
        menu.addAction(tr("Shift Positions..."), this, [this] {
            bool ok = false;
            const int by = QInputDialog::getInt(
                this, tr("Shift Positions"),
                tr("Move the selected LEDs along their string by (negative: towards 0):"), 1,
                -1023, 1023, 1, &ok);
            if (ok && by != 0) {
                shiftSelected(by);
            }
        });
        menu.addAction(tr("Count LED Kinds..."), this, &TableEditor::showLedKinds);
    }
    menu.addAction(tr("Delete"), this, [this, ids] { Q_EMIT deleteRequested(ids); });
    menu.exec(m_table->viewport()->mapToGlobal(position));
}

void TableEditor::emitEdit(edit::Command command)
{
    if (m_handler && !command.isEmpty()) {
        m_handler(std::move(command));
    }
}

} // namespace ppucconfig::app
