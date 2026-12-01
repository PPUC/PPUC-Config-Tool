#pragma once

#include <QDialog>
#include <QString>
#include <QStringList>

class QLineEdit;
class QListWidget;
class QTextBrowser;

namespace ppucconfig::app {

// The handbook (handbook/en/, built in at :/handbook/en/) in a window of its own beside the
// editor: the chapters on the left, the one chosen on the right. Links between chapters stay in
// the window, links to the web open the browser. The search finds the chapters that have the
// words and marks them in the chapter shown.
class HandbookWindow : public QDialog {
    Q_OBJECT

public:
    explicit HandbookWindow(QWidget* parent = nullptr);

    // The chapters' files, in order ("01-project-files.md", ...).
    [[nodiscard]] static QStringList chapters();
    // A chapter's title: its first heading.
    [[nodiscard]] static QString chapterTitle(const QString& file);

    // Shows a chapter; false when there is none of that file.
    bool showChapter(const QString& file);
    void search(const QString& words);

    [[nodiscard]] QString shownChapter() const { return m_shown; }
    [[nodiscard]] QTextBrowser* text() const { return m_text; }
    [[nodiscard]] QListWidget* chapterList() const { return m_chapters; }

private:
    void followLink(const QUrl& url);

    QListWidget* m_chapters = nullptr;
    QTextBrowser* m_text = nullptr;
    QLineEdit* m_search = nullptr;
    QString m_shown;
};

} // namespace ppucconfig::app
