#pragma once

#include <QPlainTextEdit>
#include <QSyntaxHighlighter>
#include <QWidget>

#include <map>
#include <vector>

#include "model/Game.h"
#include "validate/Validation.h"

class QCompleter;
class QLabel;
class QStandardItemModel;
class QPushButton;

namespace ppucconfig::app {

// Lua's colors: reserved words, strings, comments, numbers and ppuc's API.
class LuaHighlighter : public QSyntaxHighlighter {
    Q_OBJECT

public:
    explicit LuaHighlighter(QTextDocument* document);

protected:
    void highlightBlock(const QString& text) override;
};

// The text of a rule, with line numbers that carry the checks' marks, completion and
// auto-indent.
class LuaTextEdit : public QPlainTextEdit {
    Q_OBJECT

public:
    explicit LuaTextEdit(QWidget* parent = nullptr);

    void setCompleter(QCompleter* completer);
    [[nodiscard]] QCompleter* completer() const { return m_completer; }
    // The marks: line (1-based) to whether it has an error (else only warnings).
    void setMarks(std::map<int, bool> marks);
    [[nodiscard]] const std::map<int, bool>& marks() const { return m_marks; }
    // The word the completion is for: letters, digits, '_' and '.' before the cursor.
    [[nodiscard]] QString wordBeforeCursor() const;
    // Opens the completion for the word before the cursor (Ctrl+Space).
    void complete(bool evenWithoutWord);

    int gutterWidth() const;
    void paintGutter(class QPaintEvent* event);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void insertCompletion(const QModelIndex& index);
    void updateGutter(const QRect& rect, int dy);
    void markLines();

    QCompleter* m_completer = nullptr;
    QWidget* m_gutter = nullptr;
    std::map<int, bool> m_marks;
};

// A rule's Lua as the rules editor shows it: the text, a menu of handler skeletons and a line
// that says what the function at the cursor takes, or what the checks found on its line.
// Completion offers ppuc's API (model/LuaApi.h), Lua's words and the game's switches, coils and
// lamps by name, inserting the number.
class LuaEditor : public QWidget {
    Q_OBJECT

public:
    explicit LuaEditor(QWidget* parent = nullptr);

    // Fills the completion with the game's devices.
    void setGame(const model::Game& game);
    // Replaces the text without emitting textEdited.
    void setText(const QString& text);
    [[nodiscard]] QString text() const;
    // The checks' issues of this rule (field "lua"), marked at their lines.
    void setIssues(const std::vector<validate::Issue>& issues);
    // Puts the cursor at the start of the line and shows it.
    void goToLine(int line);
    // Inserts a handler's skeleton at the end, or goes to it when the rule has it already.
    void insertHandler(const QString& name);

    [[nodiscard]] LuaTextEdit* textEdit() const { return m_text; }
    [[nodiscard]] QLabel* hint() const { return m_hint; }

Q_SIGNALS:
    void textEdited(const QString& text);

private:
    void updateHint();

    LuaTextEdit* m_text = nullptr;
    QLabel* m_hint = nullptr;
    QPushButton* m_handlers = nullptr;
    QStandardItemModel* m_words = nullptr;
    int m_fixedWords = 0;
    std::map<int, QStringList> m_lineMessages;
    bool m_setting = false;
};

} // namespace ppucconfig::app
