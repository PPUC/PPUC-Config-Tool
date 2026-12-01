#include "TeamDialogs.h"

#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QHeaderView>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <set>

#include "../ComponentEditor.h"
#include "io/Json.h"

namespace ppucconfig::app {

using model::Component;
using team::MergeAction;
using value::Value;

namespace {

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

bool isConflict(MergeAction action)
{
    return action == MergeAction::Conflict || action == MergeAction::DeleteConflict ||
           action == MergeAction::RestoreConflict;
}

QString actionText(MergeAction action)
{
    switch (action) {
    case MergeAction::Take:
        return MergeDialog::tr("their change is taken");
    case MergeAction::Same:
        return MergeDialog::tr("the same in both");
    case MergeAction::Add:
        return MergeDialog::tr("added by them");
    case MergeAction::Delete:
        return MergeDialog::tr("deleted, as they did");
    case MergeAction::AlreadyDeleted:
        return MergeDialog::tr("deleted in both");
    case MergeAction::Conflict:
        return MergeDialog::tr("changed by both");
    case MergeAction::DeleteConflict:
        return MergeDialog::tr("deleted by them, changed by you");
    case MergeAction::RestoreConflict:
        return MergeDialog::tr("changed by them, deleted by you");
    }
    return {};
}

QString labelOf(const model::Game& game, const team::ChangePackage& package, const std::string& id)
{
    if (const Component* component = game.find(id)) {
        return component->kind == model::ComponentKind::Game
                   ? MergeDialog::tr("The game's settings")
                   : ComponentEditor::componentLabel(*component);
    }
    if (const Component* theirs = package.component(id)) {
        return ComponentEditor::componentLabel(*theirs);
    }
    if (const auto base = game.teamBase().find(id); base != game.teamBase().end()) {
        return ComponentEditor::componentLabel(base->second);
    }
    return MergeDialog::tr("(no longer in the project)");
}

QString fieldText(const Value* value)
{
    if (!value) {
        return MergeDialog::tr("(not set)");
    }
    if (value->isScalar()) {
        return fromUtf8(value->text());
    }
    QString text = fromUtf8(io::writeJson(*value)).simplified();
    return text.size() > 60 ? text.left(57) + QStringLiteral("...") : text;
}

} // namespace

MergeDialog::MergeDialog(const model::Game& game, const team::ChangePackage& package,
                         const team::MergePlan& plan, QWidget* parent)
    : QDialog(parent),
      m_game(game),
      m_package(package),
      m_plan(plan)
{
    setWindowTitle(tr("Merge Changes"));
    resize(900, 600);
    auto* layout = new QVBoxLayout(this);
    const QString when = QDateTime::fromMSecsSinceEpoch(package.createdMs).toString(
        QStringLiteral("yyyy-MM-dd HH:mm"));
    auto* intro = new QLabel(
        tr("<b>%1</b> shared these changes on %2.").arg(fromUtf8(package.author).toHtmlEscaped(),
                                                       when) +
            (package.comment.empty()
                 ? QString()
                 : QStringLiteral("<br><i>%1</i>")
                       .arg(fromUtf8(package.comment).toHtmlEscaped())) +
            (plan.conflictCount() > 0
                 ? QStringLiteral("<br>") +
                       tr("%n change(s) clash with yours: choose which to keep.", nullptr,
                          static_cast<int>(plan.conflictCount()))
                 : QString()),
        this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    for (const team::MergeItem& item : m_plan.items) {
        if (item.action != MergeAction::Same && item.action != MergeAction::AlreadyDeleted) {
            m_rows.push_back(&item);
        }
    }
    m_table = new QTableWidget(static_cast<int>(m_rows.size()), 3, this);
    m_table->setHorizontalHeaderLabels({tr("Part"), tr("What happens"), tr("Keep")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    for (int row = 0; row < static_cast<int>(m_rows.size()); ++row) {
        const team::MergeItem& item = *m_rows[static_cast<std::size_t>(row)];
        m_table->setItem(row, 0, new QTableWidgetItem(labelOf(game, package, item.id)));
        m_table->setItem(row, 1, new QTableWidgetItem(actionText(item.action)));
        if (isConflict(item.action)) {
            auto* choice = new QComboBox(m_table);
            choice->addItem(item.action == MergeAction::RestoreConflict ? tr("Keep it deleted")
                                                                        : tr("Keep mine"),
                            static_cast<int>(team::MergeChoice::Mine));
            choice->addItem(item.action == MergeAction::DeleteConflict ? tr("Delete it")
                                                                       : tr("Take theirs"),
                            static_cast<int>(team::MergeChoice::Theirs));
            m_table->setCellWidget(row, 2, choice);
        }
    }
    m_table->resizeColumnsToContents();
    layout->addWidget(m_table, 2);

    m_details = new QPlainTextEdit(this);
    m_details->setReadOnly(true);
    m_details->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_details->setPlaceholderText(tr("Choose a part above to see what differs."));
    layout->addWidget(m_details, 1);
    connect(m_table, &QTableWidget::currentCellChanged, this,
            [this](int row, int, int, int) { showDetails(row); });

    auto* buttons = new QDialogButtonBox(this);
    auto* allMine = buttons->addButton(tr("All Mine"), QDialogButtonBox::ActionRole);
    auto* allTheirs = buttons->addButton(tr("All Theirs"), QDialogButtonBox::ActionRole);
    buttons->addButton(tr("Merge"), QDialogButtonBox::AcceptRole);
    buttons->addButton(QDialogButtonBox::Cancel);
    allMine->setEnabled(plan.conflictCount() > 0);
    allTheirs->setEnabled(plan.conflictCount() > 0);
    connect(allMine, &QPushButton::clicked, this, [this] { chooseAll(team::MergeChoice::Mine); });
    connect(allTheirs, &QPushButton::clicked, this,
            [this] { chooseAll(team::MergeChoice::Theirs); });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void MergeDialog::chooseAll(team::MergeChoice choice)
{
    for (int row = 0; row < m_table->rowCount(); ++row) {
        if (auto* box = qobject_cast<QComboBox*>(m_table->cellWidget(row, 2))) {
            box->setCurrentIndex(box->findData(static_cast<int>(choice)));
        }
    }
}

team::MergeChoices MergeDialog::choices() const
{
    team::MergeChoices result;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        if (auto* box = qobject_cast<QComboBox*>(m_table->cellWidget(row, 2))) {
            result[m_rows[static_cast<std::size_t>(row)]->id] =
                static_cast<team::MergeChoice>(box->currentData().toInt());
        }
    }
    return result;
}

void MergeDialog::showDetails(int row)
{
    if (row < 0 || row >= static_cast<int>(m_rows.size())) {
        m_details->clear();
        return;
    }
    const std::string& id = m_rows[static_cast<std::size_t>(row)]->id;
    const Component* mine = m_game.find(id);
    const Component* theirs = m_package.component(id);
    const auto baseIt = m_game.teamBase().find(id);
    const Component* base = baseIt != m_game.teamBase().end() ? &baseIt->second : nullptr;

    // Every field that is not the same in all three.
    std::set<std::string> keys;
    for (const Component* side : {mine, theirs, base}) {
        if (side) {
            for (const Value::Member& member : side->fields.members()) {
                keys.insert(member.first);
            }
        }
    }
    QStringList lines;
    lines << QStringLiteral("%1 | %2 | %3 | %4")
                 .arg(tr("Field"), -24)
                 .arg(tr("Yours"), -20)
                 .arg(tr("Theirs"), -20)
                 .arg(tr("Before both"));
    for (const std::string& key : keys) {
        const Value* a = mine ? mine->fields.find(key) : nullptr;
        const Value* b = theirs ? theirs->fields.find(key) : nullptr;
        const Value* c = base ? base->fields.find(key) : nullptr;
        const bool same = (a && b) ? *a == *b : (!a && !b);
        if (same && (!c || (a && *a == *c))) {
            continue;
        }
        lines << QStringLiteral("%1 | %2 | %3 | %4")
                     .arg(fromUtf8(key), -24)
                     .arg(mine ? fieldText(a) : tr("(deleted)"), -20)
                     .arg(theirs ? fieldText(b) : tr("(deleted)"), -20)
                     .arg(base ? fieldText(c) : tr("(unknown)"));
    }
    if (mine && theirs && mine->attachments != theirs->attachments) {
        lines << tr("The rule's Lua differs.");
    }
    m_details->setPlainText(lines.join(QLatin1Char('\n')));
}

QString teamHistoryText(const model::Game& game)
{
    if (!game.team()) {
        return {};
    }
    QStringList blocks;
    const std::vector<model::TeamHistoryEntry>& history = game.team()->history;
    for (auto it = history.rbegin(); it != history.rend(); ++it) {
        const QString when = QDateTime::fromMSecsSinceEpoch(it->createdMs).toString(
            QStringLiteral("yyyy-MM-dd HH:mm"));
        QStringList lines;
        lines << MergeDialog::tr("%1, %2%3")
                     .arg(fromUtf8(it->author), when,
                          it->author == game.team()->member ? MergeDialog::tr(" (shared)")
                                                            : MergeDialog::tr(" (merged)"));
        lines << (it->comment.empty() ? MergeDialog::tr("  No comment")
                                      : QStringLiteral("  ") + fromUtf8(it->comment));
        auto list = [&](const QString& title, const std::vector<std::string>& ids) {
            if (ids.empty()) {
                return;
            }
            QStringList names;
            int gone = 0;
            for (const std::string& id : ids) {
                if (const Component* component = game.find(id)) {
                    names << (component->kind == model::ComponentKind::Game
                                  ? MergeDialog::tr("the game's settings")
                                  : ComponentEditor::componentLabel(*component));
                } else {
                    ++gone;
                }
            }
            if (gone > 0) {
                names << MergeDialog::tr("%n no longer in the project", nullptr, gone);
            }
            lines << QStringLiteral("  %1: %2").arg(title, names.join(QStringLiteral(", ")));
        };
        list(MergeDialog::tr("Added"), it->added);
        list(MergeDialog::tr("Changed"), it->changed);
        list(MergeDialog::tr("Deleted"), it->deleted);
        blocks << lines.join(QLatin1Char('\n'));
    }
    return blocks.isEmpty() ? MergeDialog::tr("Nothing shared or merged yet.")
                            : blocks.join(QStringLiteral("\n\n"));
}

} // namespace ppucconfig::app
