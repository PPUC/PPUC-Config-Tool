#include "HandbookWindow.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QSplitter>
#include <QTextBrowser>
#include <QTextDocument>
#include <QUrl>
#include <QVBoxLayout>

#include "Translations.h"

namespace ppucconfig::app {

namespace {

// English is the handbook's own language and complete.
const QString kEnglish = QStringLiteral(":/handbook/en/");

// A chapter in the language of the user interface, else in English.
QString readChapter(const QString& file)
{
    for (const QString& folder :
         {QStringLiteral(":/handbook/%1/").arg(currentLanguage()), kEnglish}) {
        QFile chapter(folder + file);
        if (chapter.open(QIODevice::ReadOnly)) {
            return QString::fromUtf8(chapter.readAll());
        }
    }
    return {};
}

} // namespace

HandbookWindow::HandbookWindow(QWidget* parent)
    : QDialog(parent)
    , m_chapters(new QListWidget(this))
    , m_text(new QTextBrowser(this))
    , m_search(new QLineEdit(this))
{
    setObjectName(QStringLiteral("handbook"));
    setWindowTitle(tr("PPUC Config Tool Handbook"));
    setModal(false);
    auto* layout = new QVBoxLayout(this);
    m_search->setObjectName(QStringLiteral("handbookSearch"));
    m_search->setPlaceholderText(tr("Search the handbook"));
    m_search->setClearButtonEnabled(true);
    layout->addWidget(m_search);
    auto* splitter = new QSplitter(this);
    m_chapters->setObjectName(QStringLiteral("handbookChapters"));
    for (const QString& file : chapters()) {
        auto* item = new QListWidgetItem(chapterTitle(file), m_chapters);
        item->setData(Qt::UserRole, file);
    }
    m_text->setObjectName(QStringLiteral("handbookText"));
    m_text->setOpenLinks(false);
    splitter->addWidget(m_chapters);
    splitter->addWidget(m_text);
    splitter->setStretchFactor(1, 3);
    layout->addWidget(splitter, 1);
    resize(980, 720);

    connect(m_chapters, &QListWidget::currentItemChanged, this,
            [this](QListWidgetItem* item, QListWidgetItem*) {
                if (item && item->data(Qt::UserRole).toString() != m_shown) {
                    showChapter(item->data(Qt::UserRole).toString());
                }
            });
    connect(m_text, &QTextBrowser::anchorClicked, this, &HandbookWindow::followLink);
    connect(m_search, &QLineEdit::textChanged, this, &HandbookWindow::search);
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        // The next place in the chapter, from the top again at its end.
        if (!m_text->find(m_search->text())) {
            m_text->moveCursor(QTextCursor::Start);
            m_text->find(m_search->text());
        }
    });
    if (!chapters().isEmpty()) {
        showChapter(chapters().front());
    }
}

QStringList HandbookWindow::chapters()
{
    QStringList files = QDir(kEnglish).entryList({QStringLiteral("*.md")}, QDir::Files, QDir::Name);
    files.removeAll(QStringLiteral("README.md"));
    return files;
}

QString HandbookWindow::chapterTitle(const QString& file)
{
    for (const QString& line : readChapter(file).split(QLatin1Char('\n'))) {
        if (line.startsWith(QLatin1String("# "))) {
            return line.mid(2).trimmed();
        }
    }
    return file;
}

bool HandbookWindow::showChapter(const QString& file)
{
    const QString markdown = readChapter(file);
    if (markdown.isEmpty()) {
        return false;
    }
    m_shown = file;
    m_text->setMarkdown(markdown);
    for (int i = 0; i < m_chapters->count(); ++i) {
        if (m_chapters->item(i)->data(Qt::UserRole).toString() == file) {
            m_chapters->setCurrentRow(i);
        }
    }
    if (!m_search->text().trimmed().isEmpty()) {
        m_text->find(m_search->text().trimmed());
    }
    return true;
}

void HandbookWindow::search(const QString& words)
{
    const QString wanted = words.trimmed();
    QListWidgetItem* first = nullptr;
    for (int i = 0; i < m_chapters->count(); ++i) {
        QListWidgetItem* item = m_chapters->item(i);
        const bool matches =
            wanted.isEmpty() ||
            readChapter(item->data(Qt::UserRole).toString()).contains(wanted, Qt::CaseInsensitive);
        item->setHidden(!matches);
        if (matches && !first) {
            first = item;
        }
    }
    if (wanted.isEmpty()) {
        return;
    }
    const bool shownMatches = readChapter(m_shown).contains(wanted, Qt::CaseInsensitive);
    if (!shownMatches && first) {
        showChapter(first->data(Qt::UserRole).toString());
    } else {
        m_text->moveCursor(QTextCursor::Start);
        m_text->find(wanted);
    }
}

void HandbookWindow::followLink(const QUrl& url)
{
    if (url.isRelative() && url.path().endsWith(QLatin1String(".md"))) {
        showChapter(QFileInfo(url.path()).fileName());
        if (!url.fragment().isEmpty()) {
            m_text->scrollToAnchor(url.fragment());
        }
        return;
    }
    if (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https")) {
        QDesktopServices::openUrl(url);
    }
}

} // namespace ppucconfig::app
