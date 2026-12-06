#pragma once

#include <QWidget>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "edit/History.h"
#include "model/Game.h"
#include "model/Schema.h"
#include "validate/Validation.h"

class QLabel;
class QTableWidget;

namespace ppucconfig::app {

// All components of one kind as a table, a column per field: for changing many at once. A cell
// is edited where it is (double-click, or F2), and what is set there is set in every selected
// row; "Set ... of the selected" sets a field of all selected rows from a dialog. Rows are
// copied, renumbered and deleted together. Every change is one edit command, one undo step.
class TableEditor : public QWidget {
    Q_OBJECT

public:
    explicit TableEditor(QWidget* parent = nullptr);

    // Where the edits go.
    void setEditHandler(std::function<void(edit::Command)> handler);

    // Shows the components of the kind (again, after the game changed), keeping the selection,
    // the current cell, the sorting and the scroll position.
    void show(const model::Game* game, model::ComponentKind kind);
    void setIssues(const std::vector<validate::Issue>& issues);

    [[nodiscard]] model::ComponentKind kind() const { return m_kind; }
    // The LED effects' table plays the current row's effect.
    [[nodiscard]] class LedEffectPreview* preview() const { return m_preview; }
    [[nodiscard]] QTableWidget* table() const { return m_table; }
    [[nodiscard]] std::vector<std::string> selectedIds() const;
    void selectIds(const std::vector<std::string>& ids);
    // The column of a field, or -1.
    [[nodiscard]] int columnOf(const std::string& key) const;
    // The plural title of a kind, as the tree lists the tables.
    [[nodiscard]] static QString tableTitle(model::ComponentKind kind);
    // The kinds that have a table, in the tree's order.
    [[nodiscard]] static const std::vector<model::ComponentKind>& tableKinds();

    // Sets the field in the rows: the given ones, or the selected ones when the row is one of
    // them. What the cells, the dialogs and the tests do.
    void setField(int row, int column, std::optional<value::Value> value);
    // Opens the dialog that sets the column's field in all selected rows.
    void setFieldOfSelected(int column);
    void renumberSelected();
    // LEDs: their positions on the string moved, as config-tool's "Shift string position".
    bool shiftSelected(int64_t by);
    // LEDs: how many of each kind, of the selected rows or of all.
    [[nodiscard]] std::vector<std::pair<QString, int>> ledKinds() const;
    void showLedKinds();

Q_SIGNALS:
    void openRequested(const std::string& id);
    void duplicateRequested(const std::vector<std::string>& ids);
    void copyRequested(const std::vector<std::string>& ids);
    void pasteRequested();
    void deleteRequested(const std::vector<std::string>& ids);

private:
    struct Column {
        // Null for the parent column of a kind whose parent is no field (an LED's string).
        const model::FieldSpec* spec = nullptr;
        QString title;
    };

    void rebuild();
    void showMenu(const QPoint& position);
    void pickColor(int row, int column);
    [[nodiscard]] std::string idOfRow(int row) const;
    [[nodiscard]] bool isEditable(int column) const;
    void emitEdit(edit::Command command);

    friend class FieldDelegate;

    const model::Game* m_game = nullptr;
    model::ComponentKind m_kind = model::ComponentKind::Switch;
    std::vector<Column> m_columns;
    std::function<void(edit::Command)> m_handler;
    bool m_filling = false;

    QLabel* m_title = nullptr;
    QTableWidget* m_table = nullptr;
    class LedEffectPreview* m_preview = nullptr;
};

} // namespace ppucconfig::app
