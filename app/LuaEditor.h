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
class QTimer;
class QStandardItemModel;
class QPushButton;

namespace ppucconfig::app {

class LuaLanguageServer;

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

Q_SIGNALS:
    // Lines and columns from 0. A tool tip asked for at a place of the text.
    void hoverAt(int line, int column, const QPoint& globalPosition);
    // F12, or a click with Ctrl (Cmd on macOS): where what is under it is defined.
    void definitionAt(int line, int column);

protected:
    bool event(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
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
    // Only to read: the Lua made from a rule's blocks.
    void setReadOnly(bool readOnly);
    // The checks' issues of this rule (field "lua"), marked at their lines.
    void setIssues(const std::vector<validate::Issue>& issues);
    // Puts the cursor at the start of the line and shows it.
    void goToLine(int line);
    // A short note at the text cursor, as a tool tip: where a definition outside the rules is.
    void showNote(const QString& text);
    // Inserts a handler's skeleton at the end, or goes to it when the rule has it already.
    void insertHandler(const QString& name);
    // lua-language-server (LuaLanguageServer.h) for this text, the workspace file `path`: its
    // warnings are marked beside the checks', a tool tip says what is under the mouse, and F12
    // or Ctrl+click goes to a definition.
    void setLanguageServer(LuaLanguageServer* server, const QString& path);

    [[nodiscard]] LuaTextEdit* textEdit() const { return m_text; }
    [[nodiscard]] QLabel* hint() const { return m_hint; }

Q_SIGNALS:
    void textEdited(const QString& text);
    // A definition in another file of the workspace; `line` from 1.
    void definitionRequested(const QString& path, int line);

private:
    void updateHint();
    void applyMarks();

    LuaTextEdit* m_text = nullptr;
    QLabel* m_hint = nullptr;
    QPushButton* m_handlers = nullptr;
    QStandardItemModel* m_words = nullptr;
    int m_fixedWords = 0;
    // The checks' messages and marks, and the language server's, by line from 1.
    std::map<int, QStringList> m_lineMessages;
    std::map<int, bool> m_checkMarks;
    std::map<int, QStringList> m_serverMessages;
    std::map<int, bool> m_serverMarks;
    bool m_setting = false;
    LuaLanguageServer* m_server = nullptr;
    QString m_serverPath;
    QTimer* m_serverChange = nullptr;
    int m_hoverId = 0;
    QPoint m_hoverPosition;
    int m_definitionId = 0;
};

} // namespace ppucconfig::app
