#pragma once

#include <QDialog>

#include "model/Game.h"
#include "team/Team.h"

class QPlainTextEdit;
class QTableWidget;

namespace ppucconfig::app {

// Shows what merging a partner's change package does, and lets the author decide each conflict:
// keep mine or take theirs, with both versions and the one before both changes side by side.
class MergeDialog : public QDialog {
    Q_OBJECT

public:
    MergeDialog(const model::Game& game, const team::ChangePackage& package,
                const team::MergePlan& plan, QWidget* parent = nullptr);

    [[nodiscard]] team::MergeChoices choices() const;
    // For the tests: decides every conflict.
    void chooseAll(team::MergeChoice choice);

private:
    void showDetails(int row);

    const model::Game& m_game;
    const team::ChangePackage& m_package;
    team::MergePlan m_plan;
    // The plan's items listed, by row.
    std::vector<const team::MergeItem*> m_rows;
    QTableWidget* m_table = nullptr;
    QPlainTextEdit* m_details = nullptr;
};

// The packages shared and merged in this copy, newest first, as text.
[[nodiscard]] QString teamHistoryText(const model::Game& game);

} // namespace ppucconfig::app
