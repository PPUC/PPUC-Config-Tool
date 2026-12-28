#include "LuaEditor.h"

#include <QAbstractItemView>
#include <QCompleter>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QTextBlock>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QTimer>
#include <QToolTip>
#include <QPushButton>
#include <QVBoxLayout>

#include <set>

#include "LuaLanguageServer.h"
#include "Translations.h"
#include "model/Lamps.h"
#include "model/LuaApi.h"
#include "model/Platforms.h"

namespace ppucconfig::app {

using model::Component;
using model::ComponentKind;

namespace {

constexpr int kMatchRole = Qt::UserRole + 1;
constexpr int kInsertRole = Qt::UserRole + 2;
constexpr int kHandlerRole = Qt::UserRole + 3;

// Highlighter states of a block that ends inside a long bracket: 1 + level in a comment,
// kLongString + level in a string.
constexpr int kLongString = 1001;

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

bool isNameStart(QChar c)
{
    return c.isLetter() || c == QLatin1Char('_');
}

bool isNameChar(QChar c)
{
    return c.isLetterOrNumber() || c == QLatin1Char('_');
}

bool isWordChar(QChar c)
{
    return isNameChar(c) || c == QLatin1Char('.');
}

// The level of the long bracket opening at `pos` ([[ is 0, [==[ is 2), or -1.
int longBracketLevel(const QString& text, qsizetype pos)
{
    if (pos >= text.size() || text[pos] != QLatin1Char('[')) {
        return -1;
    }
    qsizetype i = pos + 1;
    while (i < text.size() && text[i] == QLatin1Char('=')) {
        ++i;
    }
    return i < text.size() && text[i] == QLatin1Char('[') ? static_cast<int>(i - pos - 1) : -1;
}

QString longBracketClose(int level)
{
    return QLatin1Char(']') + QString(level, QLatin1Char('=')) + QLatin1Char(']');
}

QTextCharFormat textFormat(const QColor& color, bool bold = false, bool italic = false)
{
    QTextCharFormat result;
    result.setForeground(color);
    if (bold) {
        result.setFontWeight(QFont::DemiBold);
    }
    result.setFontItalic(italic);
    return result;
}

const std::set<QString>& keywordSet()
{
    static const std::set<QString> keywords = [] {
        std::set<QString> result;
        for (const std::string& keyword : model::luaKeywords()) {
            result.insert(fromUtf8(keyword));
        }
        return result;
    }();
    return keywords;
}

const std::set<QString>& libraryNameSet()
{
    static const std::set<QString> names = [] {
        std::set<QString> result;
        for (const std::string& name : model::luaLibraryNames()) {
            result.insert(fromUtf8(name));
        }
        return result;
    }();
    return names;
}

bool isApiName(const QString& name)
{
    const std::string text = name.toStdString();
    return model::isLuaApiTable(text) || model::findLuaFunction(text) ||
           model::findLuaHandler(text);
}

// The handler or function at the cursor: the name before the innermost open parenthesis, else
// the dotted word the cursor is in.
QString nameAtCursor(const QTextCursor& cursor)
{
    const QString line = cursor.block().text();
    const qsizetype column = cursor.positionInBlock();
    int depth = 0;
    for (qsizetype i = column - 1; i >= 0; --i) {
        if (line[i] == QLatin1Char(')')) {
            ++depth;
        } else if (line[i] == QLatin1Char('(')) {
            if (depth == 0) {
                qsizetype start = i;
                while (start > 0 && isWordChar(line[start - 1])) {
                    --start;
                }
                if (start < i) {
                    return line.mid(start, i - start);
                }
            } else {
                --depth;
            }
        }
    }
    qsizetype start = column;
    while (start > 0 && isWordChar(line[start - 1])) {
        --start;
    }
    qsizetype end = column;
    while (end < line.size() && isWordChar(line[end])) {
        ++end;
    }
    return line.mid(start, end - start);
}

// Opens a block: the next line is indented one step further.
bool opensBlock(const QString& trimmed)
{
    static const QStringList endings = {QStringLiteral(" then"), QStringLiteral(" do"),
                                        QStringLiteral("{")};
    if (trimmed == QLatin1String("else") || trimmed == QLatin1String("repeat") ||
        trimmed == QLatin1String("do")) {
        return true;
    }
    for (const QString& ending : endings) {
        if (trimmed.endsWith(ending)) {
            return true;
        }
    }
    const qsizetype function = trimmed.indexOf(QLatin1String("function"));
    return function >= 0 && trimmed.endsWith(QLatin1Char(')')) &&
           !trimmed.contains(QLatin1String(" end"));
}

class Gutter : public QWidget {
public:
    explicit Gutter(LuaTextEdit* editor)
        : QWidget(editor)
        , m_editor(editor)
    {
    }

    QSize sizeHint() const override { return {m_editor->gutterWidth(), 0}; }

protected:
    void paintEvent(QPaintEvent* event) override { m_editor->paintGutter(event); }

private:
    LuaTextEdit* m_editor;
};

} // namespace

LuaHighlighter::LuaHighlighter(QTextDocument* document)
    : QSyntaxHighlighter(document)
{
}

void LuaHighlighter::highlightBlock(const QString& text)
{
    static const QTextCharFormat keyword = textFormat(QColor(0x3b, 0x6f, 0xd4), true);
    static const QTextCharFormat string = textFormat(QColor(0x2e, 0x9b, 0x57));
    static const QTextCharFormat comment = textFormat(QColor(0x88, 0x88, 0x88), false, true);
    static const QTextCharFormat number = textFormat(QColor(0xc0, 0x6a, 0x20));
    static const QTextCharFormat api = textFormat(QColor(0x9b, 0x4d, 0xca), true);
    static const QTextCharFormat library = textFormat(QColor(0x20, 0x90, 0xa0));

    const qsizetype size = text.size();
    qsizetype i = 0;
    const int previous = previousBlockState();
    if (previous > 0) {
        const bool inString = previous >= kLongString;
        const int level = inString ? previous - kLongString : previous - 1;
        const qsizetype close = text.indexOf(longBracketClose(level));
        if (close < 0) {
            setFormat(0, static_cast<int>(size), inString ? string : comment);
            setCurrentBlockState(previous);
            return;
        }
        i = close + level + 2;
        setFormat(0, static_cast<int>(i), inString ? string : comment);
    }

    // A long bracket from `start`, its opening at `open`: to its close or on into the next block.
    const auto longBracket = [&](qsizetype start, qsizetype open, int level,
                                 const QTextCharFormat& form, int state) {
        const qsizetype close = text.indexOf(longBracketClose(level), open + level + 2);
        if (close < 0) {
            setFormat(static_cast<int>(start), static_cast<int>(size - start), form);
            setCurrentBlockState(state);
            return size;
        }
        const qsizetype end = close + level + 2;
        setFormat(static_cast<int>(start), static_cast<int>(end - start), form);
        return end;
    };

    setCurrentBlockState(0);
    while (i < size) {
        const QChar c = text[i];
        if (c == QLatin1Char('-') && i + 1 < size && text[i + 1] == QLatin1Char('-')) {
            const int level = longBracketLevel(text, i + 2);
            if (level >= 0) {
                i = longBracket(i, i + 2, level, comment, 1 + level);
                continue;
            }
            setFormat(static_cast<int>(i), static_cast<int>(size - i), comment);
            return;
        }
        if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            qsizetype end = i + 1;
            while (end < size && text[end] != c) {
                end += text[end] == QLatin1Char('\\') ? 2 : 1;
            }
            end = std::min(end + 1, size);
            setFormat(static_cast<int>(i), static_cast<int>(end - i), string);
            i = end;
            continue;
        }
        if (c == QLatin1Char('[')) {
            const int level = longBracketLevel(text, i);
            if (level >= 0) {
                i = longBracket(i, i, level, string, kLongString + level);
                continue;
            }
        }
        if (c.isDigit() ||
            (c == QLatin1Char('.') && i + 1 < size && text[i + 1].isDigit())) {
            qsizetype end = i;
            while (end < size &&
                   (text[end].isLetterOrNumber() || text[end] == QLatin1Char('.') ||
                    ((text[end] == QLatin1Char('-') || text[end] == QLatin1Char('+')) &&
                     end > i && (text[end - 1] == QLatin1Char('e') ||
                                 text[end - 1] == QLatin1Char('E') ||
                                 text[end - 1] == QLatin1Char('p') ||
                                 text[end - 1] == QLatin1Char('P'))))) {
                ++end;
            }
            setFormat(static_cast<int>(i), static_cast<int>(end - i), number);
            i = end;
            continue;
        }
        if (isNameStart(c)) {
            qsizetype end = i;
            while (end < size && isNameChar(text[end])) {
                ++end;
            }
            const QString first = text.mid(i, end - i);
            if (keywordSet().count(first)) {
                setFormat(static_cast<int>(i), static_cast<int>(end - i), keyword);
                i = end;
                continue;
            }
            while (end + 1 < size && text[end] == QLatin1Char('.') && isNameStart(text[end + 1])) {
                ++end;
                while (end < size && isNameChar(text[end])) {
                    ++end;
                }
            }
            const QString name = text.mid(i, end - i);
            if (first == QLatin1String("ppuc")) {
                // As far as the name is ppuc's: a helper on the table stays plain.
                QString known = name;
                while (!known.isEmpty() && !isApiName(known)) {
                    known.truncate(std::max<qsizetype>(known.lastIndexOf(QLatin1Char('.')), 0));
                }
                setFormat(static_cast<int>(i), static_cast<int>(known.size()), api);
            } else if (libraryNameSet().count(first)) {
                setFormat(static_cast<int>(i), static_cast<int>(end - i), library);
            }
            i = end;
            continue;
        }
        ++i;
    }
}

LuaTextEdit::LuaTextEdit(QWidget* parent)
    : QPlainTextEdit(parent)
    , m_gutter(new Gutter(this))
{
    setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setTabStopDistance(fontMetrics().horizontalAdvance(QLatin1Char(' ')) * 2);
    connect(document(), &QTextDocument::blockCountChanged, this,
            [this] { setViewportMargins(gutterWidth(), 0, 0, 0); });
    connect(this, &QPlainTextEdit::updateRequest, this, &LuaTextEdit::updateGutter);
    setViewportMargins(gutterWidth(), 0, 0, 0);
}

void LuaTextEdit::setCompleter(QCompleter* completer)
{
    m_completer = completer;
    m_completer->setWidget(this);
    connect(m_completer, qOverload<const QModelIndex&>(&QCompleter::activated), this,
            &LuaTextEdit::insertCompletion);
}

void LuaTextEdit::setMarks(std::map<int, bool> marks)
{
    m_marks = std::move(marks);
    markLines();
    m_gutter->update();
}

QString LuaTextEdit::wordBeforeCursor() const
{
    const QTextCursor cursor = textCursor();
    const QString line = cursor.block().text();
    qsizetype start = cursor.positionInBlock();
    while (start > 0 && isWordChar(line[start - 1])) {
        --start;
    }
    return line.mid(start, cursor.positionInBlock() - start);
}

void LuaTextEdit::complete(bool evenWithoutWord)
{
    if (!m_completer) {
        return;
    }
    const QString prefix = wordBeforeCursor();
    if (prefix.isEmpty() && !evenWithoutWord) {
        m_completer->popup()->hide();
        return;
    }
    m_completer->setCompletionPrefix(prefix);
    if (m_completer->completionCount() == 0) {
        m_completer->popup()->hide();
        return;
    }
    m_completer->popup()->setCurrentIndex(m_completer->completionModel()->index(0, 0));
    QRect rect = cursorRect();
    rect.setWidth(m_completer->popup()->sizeHintForColumn(0) +
                  m_completer->popup()->verticalScrollBar()->sizeHint().width());
    m_completer->complete(rect);
}

void LuaTextEdit::insertCompletion(const QModelIndex& index)
{
    QString insert = index.data(kInsertRole).toString();
    const bool handler = index.data(kHandlerRole).toBool();
    QTextCursor cursor = textCursor();
    const qsizetype prefix = wordBeforeCursor().size();
    cursor.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, static_cast<int>(prefix));
    const QString before = cursor.block().text().left(cursor.selectionStart() -
                                                       cursor.block().position());
    if (handler && before.trimmed().endsWith(QLatin1String("function"))) {
        insert.remove(0, QStringLiteral("function ").size());
    }
    const QString after = cursor.block().text().mid(cursor.selectionEnd() -
                                                    cursor.block().position());
    if (insert.endsWith(QLatin1Char('(')) && after.startsWith(QLatin1Char('('))) {
        insert.chop(1);
    }
    cursor.insertText(insert);
    if (handler) {
        // Into the handler's body.
        cursor.movePosition(QTextCursor::Up);
        cursor.movePosition(QTextCursor::EndOfLine);
    }
    setTextCursor(cursor);
}

bool LuaTextEdit::event(QEvent* event)
{
    if (event->type() == QEvent::ToolTip) {
        auto* help = static_cast<QHelpEvent*>(event);
        const QTextCursor cursor =
            cursorForPosition(viewport()->mapFrom(this, help->pos()));
        Q_EMIT hoverAt(cursor.blockNumber(), cursor.positionInBlock(), help->globalPos());
        return true;
    }
    return QPlainTextEdit::event(event);
}

void LuaTextEdit::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && (event->modifiers() & Qt::ControlModifier)) {
        const QTextCursor cursor = cursorForPosition(event->position().toPoint());
        setTextCursor(cursor);
        Q_EMIT definitionAt(cursor.blockNumber(), cursor.positionInBlock());
        return;
    }
    QPlainTextEdit::mousePressEvent(event);
}

void LuaTextEdit::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_F12) {
        const QTextCursor cursor = textCursor();
        Q_EMIT definitionAt(cursor.blockNumber(), cursor.positionInBlock());
        return;
    }
    const bool popupOpen = m_completer && m_completer->popup()->isVisible();
    if (popupOpen) {
        switch (event->key()) {
        case Qt::Key_Enter:
        case Qt::Key_Return:
        case Qt::Key_Escape:
        case Qt::Key_Tab:
        case Qt::Key_Backtab:
            // The completer's popup takes them.
            event->ignore();
            return;
        default:
            break;
        }
    }
    const bool control = event->modifiers() & (Qt::ControlModifier | Qt::MetaModifier);
    if (control && event->key() == Qt::Key_Space) {
        complete(true);
        return;
    }
    if (event->key() == Qt::Key_Tab && event->modifiers() == Qt::NoModifier) {
        insertPlainText(QStringLiteral("  "));
        return;
    }
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) &&
        !(event->modifiers() & Qt::ShiftModifier)) {
        const QString line = textCursor().block().text();
        QString indent;
        for (const QChar c : line) {
            if (c != QLatin1Char(' ') && c != QLatin1Char('\t')) {
                break;
            }
            indent += c;
        }
        const QString beforeCursor = line.left(textCursor().positionInBlock()).trimmed();
        if (opensBlock(beforeCursor)) {
            indent += QStringLiteral("  ");
        }
        insertPlainText(QLatin1Char('\n') + indent);
        ensureCursorVisible();
        return;
    }

    QPlainTextEdit::keyPressEvent(event);

    const QString typed = event->text();
    if (!typed.isEmpty() && isWordChar(typed.back())) {
        const QString prefix = wordBeforeCursor();
        const bool apiWord = prefix.startsWith(QLatin1String("ppuc."));
        if ((prefix.size() >= 3 && !prefix[0].isDigit()) || apiWord) {
            complete(false);
        } else if (popupOpen) {
            m_completer->popup()->hide();
        }
    } else if (popupOpen && event->key() == Qt::Key_Backspace) {
        complete(false);
    } else if (popupOpen && !typed.isEmpty()) {
        m_completer->popup()->hide();
    }
}

void LuaTextEdit::resizeEvent(QResizeEvent* event)
{
    QPlainTextEdit::resizeEvent(event);
    const QRect area = contentsRect();
    m_gutter->setGeometry(QRect(area.left(), area.top(), gutterWidth(), area.height()));
}

int LuaTextEdit::gutterWidth() const
{
    int digits = 1;
    for (int count = std::max(1, blockCount()); count >= 10; count /= 10) {
        ++digits;
    }
    // Room for the mark before the number.
    return fontMetrics().horizontalAdvance(QLatin1Char('9')) * (digits + 2) + 8;
}

void LuaTextEdit::updateGutter(const QRect& rect, int dy)
{
    if (dy != 0) {
        m_gutter->scroll(0, dy);
    } else {
        m_gutter->update(0, rect.y(), m_gutter->width(), rect.height());
    }
}

void LuaTextEdit::paintGutter(QPaintEvent* event)
{
    QPainter painter(m_gutter);
    painter.fillRect(event->rect(), palette().color(QPalette::AlternateBase));
    QTextBlock block = firstVisibleBlock();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    const int height = fontMetrics().height();
    while (block.isValid() && top <= event->rect().bottom()) {
        const int bottom = top + qRound(blockBoundingRect(block).height());
        if (block.isVisible() && bottom >= event->rect().top()) {
            const int line = block.blockNumber() + 1;
            const auto mark = m_marks.find(line);
            if (mark != m_marks.end()) {
                const int size = height / 2;
                painter.setRenderHint(QPainter::Antialiasing);
                painter.setPen(Qt::NoPen);
                painter.setBrush(mark->second ? QColor(0xd0, 0x30, 0x30) : QColor(0xe0, 0xa0, 0x00));
                painter.drawEllipse(3, top + (height - size) / 2, size, size);
            }
            painter.setPen(palette().color(QPalette::PlaceholderText));
            painter.drawText(0, top, m_gutter->width() - 4, height, Qt::AlignRight,
                             QString::number(line));
        }
        block = block.next();
        top = bottom;
    }
}

void LuaTextEdit::markLines()
{
    QList<QTextEdit::ExtraSelection> selections;
    for (const auto& [line, error] : m_marks) {
        const QTextBlock block = document()->findBlockByNumber(line - 1);
        if (!block.isValid()) {
            continue;
        }
        QTextEdit::ExtraSelection selection;
        selection.format.setBackground(error ? QColor(0xd0, 0x30, 0x30, 50)
                                             : QColor(0xe0, 0xa0, 0x00, 50));
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.cursor = QTextCursor(block);
        selections << selection;
    }
    setExtraSelections(selections);
}

LuaEditor::LuaEditor(QWidget* parent)
    : QWidget(parent)
    , m_text(new LuaTextEdit(this))
    , m_hint(new QLabel(this))
    , m_handlers(new QPushButton(this))
    , m_words(new QStandardItemModel(this))
{
    setObjectName(QStringLiteral("luaEditor"));
    m_text->setObjectName(QStringLiteral("lua"));
    new LuaHighlighter(m_text->document());

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* bar = new QHBoxLayout;
    m_handlers->setObjectName(QStringLiteral("luaHandlers"));
    m_handlers->setText(tr("Add Handler"));
    auto* menu = new QMenu(m_handlers);
    for (const model::LuaHandler& handler : model::luaHandlers()) {
        const QString name = fromUtf8(handler.name);
        QAction* action = menu->addAction(QStringLiteral("%1(%2)").arg(
            name.mid(QStringLiteral("ppuc.").size()), fromUtf8(handler.parameters)));
        action->setToolTip(fromUtf8(handler.description));
        connect(action, &QAction::triggered, this, [this, name] { insertHandler(name); });
    }
    menu->setToolTipsVisible(true);
    m_handlers->setMenu(menu);
    bar->addWidget(m_handlers);
    auto* help = new QLabel(tr("Ctrl+Space completes ppuc's functions, Lua's words and the "
                               "game's switches, coils and lamps by name."),
                            this);
    help->setEnabled(false);
    // Wrapped: a narrow editor beside the rule's details must not be widened by it.
    help->setWordWrap(true);
    help->setMinimumWidth(0);
    bar->addWidget(help, 1);
    layout->addLayout(bar);
    layout->addWidget(m_text, 1);
    m_hint->setObjectName(QStringLiteral("luaHint"));
    m_hint->setTextFormat(Qt::PlainText);
    m_hint->setWordWrap(true);
    m_hint->setMinimumHeight(m_hint->fontMetrics().height() * 2);
    m_hint->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    layout->addWidget(m_hint);

    // The words that do not depend on the game.
    const auto add = [this](const QString& display, const QString& match, const QString& insert,
                            const QString& tip, bool handler) {
        auto* item = new QStandardItem(display);
        item->setData(match, kMatchRole);
        item->setData(insert, kInsertRole);
        item->setData(handler, kHandlerRole);
        item->setToolTip(tip);
        item->setEditable(false);
        m_words->appendRow(item);
    };
    for (const model::LuaFunction& function : model::luaFunctions()) {
        const QString name = fromUtf8(function.name);
        add(QStringLiteral("%1(%2)").arg(name, fromUtf8(function.parameters)), name,
            name + QLatin1Char('('), fromUtf8(function.description), false);
    }
    for (const model::LuaHandler& handler : model::luaHandlers()) {
        const QString name = fromUtf8(handler.name);
        QString skeleton = fromUtf8(model::handlerTemplate(handler));
        skeleton.chop(1);
        add(QStringLiteral("function %1(%2)").arg(name, fromUtf8(handler.parameters)), name,
            skeleton, fromUtf8(handler.description), true);
    }
    for (const std::string& word : model::luaKeywords()) {
        add(fromUtf8(word), fromUtf8(word), fromUtf8(word), {}, false);
    }
    for (const std::string& word : model::luaLibraryNames()) {
        add(fromUtf8(word), fromUtf8(word), fromUtf8(word), {}, false);
    }
    m_fixedWords = m_words->rowCount();

    auto* completer = new QCompleter(m_words, this);
    completer->setCompletionRole(kMatchRole);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setFilterMode(Qt::MatchContains);
    completer->setModelSorting(QCompleter::UnsortedModel);
    completer->setMaxVisibleItems(12);
    m_text->setCompleter(completer);

    connect(m_text, &QPlainTextEdit::textChanged, this, [this] {
        if (!m_setting) {
            Q_EMIT textEdited(m_text->toPlainText());
        }
        if (m_server) {
            m_serverChange->start();
        }
    });
    // The server gets the text once typing pauses.
    m_serverChange = new QTimer(this);
    m_serverChange->setSingleShot(true);
    m_serverChange->setInterval(300);
    connect(m_serverChange, &QTimer::timeout, this, [this] {
        if (m_server) {
            m_server->change(m_serverPath, m_text->toPlainText());
        }
    });
    connect(m_text, &LuaTextEdit::hoverAt, this,
            [this](int line, int column, const QPoint& global) {
                if (!m_server) {
                    return;
                }
                m_hoverPosition = global;
                m_hoverId = m_server->hover(m_serverPath, line, column);
            });
    connect(m_text, &LuaTextEdit::definitionAt, this, [this](int line, int column) {
        if (m_server) {
            m_definitionId = m_server->definition(m_serverPath, line, column);
        }
    });
    connect(m_text, &QPlainTextEdit::cursorPositionChanged, this, &LuaEditor::updateHint);
}

void LuaEditor::setGame(const model::Game& game)
{
    m_words->removeRows(m_fixedWords, m_words->rowCount() - m_fixedWords);
    const auto addNumber = [this](const QString& what, const Component& component,
                                  int64_t runtimeNumber) {
        const QString number = QString::number(runtimeNumber);
        const QString description = fromUtf8(model::textField(component.fields, "description"));
        const QString label = what + QLatin1Char(' ') + number + QStringLiteral("  ") + description;
        auto* item = new QStandardItem(label);
        item->setData(label, kMatchRole);
        item->setData(number, kInsertRole);
        item->setData(false, kHandlerRole);
        item->setEditable(false);
        m_words->appendRow(item);
    };
    const auto add = [&addNumber](const QString& what, const Component& component) {
        // As the rules get it: a switch of PinMAME's below 0 is 240 and up there.
        addNumber(what, component, model::runtimeNumber(component));
    };
    for (const ComponentKind kind : {ComponentKind::Switch, ComponentKind::MatrixSwitch}) {
        for (const Component* component : game.ofKind(kind)) {
            add(tr("switch"), *component);
        }
    }
    for (const Component* component : game.ofKind(ComponentKind::Output)) {
        if (model::isGiOutput(*component)) {
            continue;
        }
        const std::string type = model::textField(component->fields, "type");
        add(type.empty() ? tr("output") : fromUtf8(type), *component);
    }
    for (const Component* component : game.ofKind(ComponentKind::MatrixLamp)) {
        add(tr("lamp"), *component);
    }
    for (const Component* component : game.ofKind(ComponentKind::Led)) {
        if (model::mixesLamps(component->fields)) {
            for (const int64_t lamp : model::lampsOf(*component)) {
                addNumber(tr("LED"), *component, lamp);
            }
        } else if (model::intField(component->fields, "number") > 0) {
            add(tr("LED"), *component);
        }
    }
}

void LuaEditor::setText(const QString& text)
{
    m_setting = true;
    m_text->setPlainText(text);
    m_setting = false;
}

void LuaEditor::setReadOnly(bool readOnly)
{
    m_text->setReadOnly(readOnly);
    m_handlers->setVisible(!readOnly);
}

QString LuaEditor::text() const
{
    return m_text->toPlainText();
}

void LuaEditor::setIssues(const std::vector<validate::Issue>& issues)
{
    m_lineMessages.clear();
    m_checkMarks.clear();
    for (const validate::Issue& issue : issues) {
        if (issue.field != "lua" || issue.line <= 0) {
            continue;
        }
        const bool error = issue.severity == validate::Severity::Error;
        m_checkMarks[issue.line] = m_checkMarks[issue.line] || error;
        m_lineMessages[issue.line] << (error ? tr("Error: %1") : tr("Warning: %1"))
                                          .arg(translated(issue.text, issue.message));
    }
    applyMarks();
}

void LuaEditor::applyMarks()
{
    std::map<int, bool> marks = m_checkMarks;
    for (const auto& [line, error] : m_serverMarks) {
        marks[line] = marks[line] || error;
    }
    m_text->setMarks(std::move(marks));
    updateHint();
}

void LuaEditor::setLanguageServer(LuaLanguageServer* server, const QString& path)
{
    m_server = server;
    m_serverPath = path;
    if (!server) {
        return;
    }
    connect(server, &LuaLanguageServer::diagnostics, this,
            [this](const QString& file, const QList<LuaLanguageServer::Diagnostic>& found) {
                if (file != m_serverPath) {
                    return;
                }
                m_serverMessages.clear();
                m_serverMarks.clear();
                for (const LuaLanguageServer::Diagnostic& diagnostic : found) {
                    const int line = diagnostic.line + 1;
                    m_serverMarks[line] = m_serverMarks[line] || diagnostic.error;
                    m_serverMessages[line]
                        << tr("lua-language-server: %1").arg(diagnostic.message);
                }
                applyMarks();
            });
    connect(server, &LuaLanguageServer::hoverReady, this, [this](int id, const QString& text) {
        if (id == m_hoverId && !text.isEmpty() && m_text->underMouse()) {
            QToolTip::showText(m_hoverPosition, text, m_text);
        }
    });
    connect(server, &LuaLanguageServer::definitionReady, this,
            [this](int id, const QString& file, int line) {
                if (id != m_definitionId || file.isEmpty()) {
                    return;
                }
                if (file == m_serverPath) {
                    goToLine(line + 1);
                } else {
                    Q_EMIT definitionRequested(file, line + 1);
                }
            });
    server->change(path, m_text->toPlainText());
}

void LuaEditor::goToLine(int line)
{
    const QTextBlock block = m_text->document()->findBlockByNumber(std::max(0, line - 1));
    if (!block.isValid()) {
        return;
    }
    m_text->setTextCursor(QTextCursor(block));
    m_text->centerCursor();
    m_text->setFocus();
}

void LuaEditor::showNote(const QString& text)
{
    const QPoint at = m_text->viewport()->mapToGlobal(m_text->cursorRect().bottomLeft());
    QToolTip::showText(at, text, m_text);
}

void LuaEditor::insertHandler(const QString& name)
{
    const QString text = m_text->toPlainText();
    const qsizetype existing = text.indexOf(QStringLiteral("function ") + name + QLatin1Char('('));
    if (existing >= 0) {
        goToLine(static_cast<int>(text.left(existing).count(QLatin1Char('\n'))) + 1);
        return;
    }
    const model::LuaHandler* handler = model::findLuaHandler(name.toStdString());
    if (!handler) {
        return;
    }
    QString insert = fromUtf8(model::handlerTemplate(*handler));
    if (!text.isEmpty()) {
        insert.prepend(text.endsWith(QStringLiteral("\n\n")) ? QString()
                       : text.endsWith(QLatin1Char('\n')) ? QStringLiteral("\n")
                                                          : QStringLiteral("\n\n"));
    }
    QTextCursor cursor(m_text->document());
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(insert);
    // Into the body: the line after the signature.
    cursor.movePosition(QTextCursor::Up, QTextCursor::MoveAnchor, 2);
    cursor.movePosition(QTextCursor::EndOfLine);
    m_text->setTextCursor(cursor);
    m_text->setFocus();
}

void LuaEditor::updateHint()
{
    const QTextCursor cursor = m_text->textCursor();
    QStringList lines;
    for (const auto* found : {&m_lineMessages, &m_serverMessages}) {
        const auto messages = found->find(cursor.blockNumber() + 1);
        if (messages != found->end()) {
            lines << messages->second;
        }
    }
    const std::string name = nameAtCursor(cursor).toStdString();
    if (const model::LuaFunction* function = model::findLuaFunction(name)) {
        QString text = QStringLiteral("%1(%2): %3")
                           .arg(fromUtf8(function->name), fromUtf8(function->parameters),
                                fromUtf8(function->description));
        if (function->scriptEngineOnly) {
            text += QLatin1Char(' ') + tr("Only under engine: script.");
        }
        lines << text;
    } else if (const model::LuaHandler* handler = model::findLuaHandler(name)) {
        lines << QStringLiteral("function %1(%2): %3")
                     .arg(fromUtf8(handler->name), fromUtf8(handler->parameters),
                          fromUtf8(handler->description));
    }
    m_hint->setText(lines.join(QLatin1Char('\n')));
}

} // namespace ppucconfig::app
