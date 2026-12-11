#include "ProjectDocument.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QImage>
#include <QMessageBox>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QPushButton>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextImageFormat>
#include <QTextTable>
#include <QAbstractTextDocumentLayout>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <map>
#include <optional>
#include <vector>

#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "model/Game.h"
#include "project/ProjectFile.h"

namespace ppucconfig::app {

namespace {

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return {bytes.constData(), static_cast<std::size_t>(bytes.size())};
}

// A copy of the file for the system's viewer.
void openExternally(const std::string& path, const std::string& bytes)
{
    const QString folder = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                               .filePath(QStringLiteral("ppuc-config-documents"));
    QDir().mkpath(folder);
    const QString target = QDir(folder).filePath(QFileInfo(fromUtf8(path)).fileName());
    if (io::writeTextFile(io::pathFromUtf8(toUtf8(target)), bytes)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(target));
    }
}

// The pictures beside a document: the project's files in its folder and below, by the path
// the Markdown names them with ("handbook/map.png"). Read when a picture is asked for, since the
// files may be inside the project's zip.
class DocumentPictures {
public:
    DocumentPictures(const model::Game& game, const std::string& path)
        : m_folder(QFileInfo(fromUtf8(path)).path())
    {
        const std::string prefix = toUtf8(m_folder) + "/";
        for (const model::Asset& asset : game.assets()) {
            if (asset.path.rfind(prefix, 0) == 0) {
                m_assets.push_back(asset);
            }
        }
    }

    // The picture the Markdown names by `name`; a null image when there is none.
    QImage picture(const QUrl& name) const
    {
        if (!name.isRelative() || !name.scheme().isEmpty()) {
            return {};
        }
        const std::string path = toUtf8(QDir::cleanPath(m_folder + QLatin1Char('/') + name.path()));
        const auto asset = std::find_if(m_assets.begin(), m_assets.end(),
                                        [&](const model::Asset& a) { return a.path == path; });
        QImage image;
        if (asset != m_assets.end()) {
            if (const std::optional<std::string> bytes = project::readAsset(*asset)) {
                image.loadFromData(reinterpret_cast<const uchar*>(bytes->data()),
                                   static_cast<int>(bytes->size()));
            }
        }
        return image;
    }

private:
    QString m_folder;
    std::vector<model::Asset> m_assets;
};

// The document's view, its pictures read from the project.
class DocumentBrowser : public QTextBrowser {
public:
    DocumentBrowser(const model::Game& game, const std::string& path, QWidget* parent)
        : QTextBrowser(parent),
          m_pictures(game, path)
    {
    }

protected:
    QVariant loadResource(int type, const QUrl& name) override
    {
        if (type == QTextDocument::ImageResource) {
            const QImage image = m_pictures.picture(name);
            if (!image.isNull()) {
                return image;
            }
        }
        return QTextBrowser::loadResource(type, name);
    }

private:
    DocumentPictures m_pictures;
};

// The document for print, its pictures read from the project.
class PrintDocument : public QTextDocument {
public:
    explicit PrintDocument(DocumentPictures pictures)
        : m_pictures(std::move(pictures))
    {
    }

protected:
    QVariant loadResource(int type, const QUrl& name) override
    {
        if (type == QTextDocument::ImageResource) {
            const QImage image = m_pictures.picture(name);
            if (!image.isNull()) {
                return image;
            }
        }
        return QTextDocument::loadResource(type, name);
    }

private:
    DocumentPictures m_pictures;
};

// Print rules of the PDF (points; the page is laid out in points, text and pictures in one scale).
constexpr double kHeadingSpaceAbove[] = {0, 0, 20, 14, 10};   // by heading level, 1..4
constexpr double kPortraitWidth = 0.38;    // a picture taller than wide: of the text's width
constexpr double kLandscapeWidth = 0.55;   // any other picture: at most this much of it

// A heading's anchor as GitHub makes it, which the Markdown's links name (#71-what-did-you-call):
// letters and digits in lower case, spaces as hyphens, hyphens and underscores kept, the rest
// left out.
QString headingAnchor(const QString& text)
{
    QString out;
    for (const QChar c : text.trimmed()) {
        if (c.isLetterOrNumber()) {
            out += c.toLower();
        } else if (c == QLatin1Char(' ')) {
            out += QLatin1Char('-');
        } else if (c == QLatin1Char('-') || c == QLatin1Char('_')) {
            out += c;
        }
    }
    return out;
}

int headingLevel(const QTextBlock& block)
{
    return block.isValid() ? block.blockFormat().headingLevel() : 0;
}

// The PDF of a Markdown document, laid out for print on A4:
// - a picture before the first heading is the cover, alone on the first page;
// - a chapter (##) starts on a new page, and every heading has room above it;
// - a picture taller than wide (a map beside the text) floats right at the start of its section,
//   the text running round it, and that section starts on a new page;
// - any other picture is centred, at most a little more than half the width;
// - a table that would run over a page break starts on the next page, when it fits on one.
bool writePdf(const std::string& markdown, DocumentPictures pictures, const QString& title,
              const QString& file)
{
    const QPageLayout page(QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(18, 18, 18, 18),
                           QPageLayout::Millimeter);
    const QSizeF area = page.paintRect(QPageLayout::Point).size();
    PrintDocument document(std::move(pictures));
    QFont font = document.defaultFont();
    font.setPointSizeF(10);
    document.setDefaultFont(font);
    document.setMarkdown(fromUtf8(markdown));
    document.setPageSize(area);

    // The pictures. First every picture's size where it is; then the maps (taller than wide) move,
    // last first, into a frame floating right at the start of their section.
    struct Picture {
        int position;
        QTextImageFormat format;
        QSize size;
    };
    const auto findPictures = [&] {
        std::vector<Picture> found;
        for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                const QTextFragment fragment = it.fragment();
                if (!fragment.charFormat().isImageFormat()) {
                    continue;
                }
                const QTextImageFormat format = fragment.charFormat().toImageFormat();
                const QImage image =
                    document.resource(QTextDocument::ImageResource, QUrl(format.name())).value<QImage>();
                if (!image.isNull()) {
                    found.push_back({fragment.position(), format, image.size()});
                }
            }
        }
        return found;
    };
    // A picture before the first heading is the cover: alone on the first page, as large as it fits.
    int firstHeading = document.characterCount();
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        if (headingLevel(block) > 0) {
            firstHeading = block.position();
            break;
        }
    }
    const auto isCover = [&](const Picture& picture) { return picture.position < firstHeading; };
    for (const Picture& picture : findPictures()) {
        QTextImageFormat format = picture.format;
        const double w = picture.size.width(), h = picture.size.height();
        if (isCover(picture)) {
            const double scale = std::min(area.width() / w, (area.height() - 2) / h);
            format.setWidth(w * scale);
            format.setHeight(h * scale);
            QTextCursor cursor(&document);
            cursor.setPosition(picture.position);
            cursor.setPosition(picture.position + 1, QTextCursor::KeepAnchor);
            cursor.setCharFormat(format);
            QTextBlockFormat cover = cursor.block().blockFormat();
            cover.setAlignment(Qt::AlignHCenter);
            cover.setTopMargin(0);
            cover.setBottomMargin(0);
            cursor.setBlockFormat(cover);
            const QTextBlock next = cursor.block().next();
            if (next.isValid()) {
                QTextBlockFormat after = next.blockFormat();
                after.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
                QTextCursor(next).setBlockFormat(after);
            }
            continue;
        }
        const double width = h > w ? std::min(area.width() * kPortraitWidth, area.height() * 0.8 * w / h)
                                   : std::min({area.width() * kLandscapeWidth, area.height() * 0.6 * w / h, w});
        format.setWidth(width);
        format.setHeight(width * h / w);
        QTextCursor cursor(&document);
        cursor.setPosition(picture.position);
        cursor.setPosition(picture.position + 1, QTextCursor::KeepAnchor);
        cursor.setCharFormat(format);
        if (h <= w) {
            QTextBlockFormat centred = cursor.block().blockFormat();
            centred.setAlignment(Qt::AlignHCenter);
            cursor.setBlockFormat(centred);
        }
    }
    std::vector<QTextCursor> breakBefore;   // the headings of sections with a floating map (cursors
                                            // follow the edits)
    std::vector<Picture> maps;
    for (const Picture& picture : findPictures()) {
        if (picture.size.height() > picture.size.width() && !isCover(picture)) {
            maps.push_back(picture);
        }
    }
    for (auto it = maps.rbegin(); it != maps.rend(); ++it) {
        QTextCursor cursor(&document);
        cursor.setPosition(it->position);
        QTextBlock heading = cursor.block().previous();
        while (heading.isValid() && headingLevel(heading) == 0) {
            heading = heading.previous();
        }
        // the picture as sized above, out of its paragraph (with the paragraph when that holds
        // nothing else)
        QTextCursor read(&document);
        read.setPosition(it->position + 1);
        const QTextImageFormat sized = read.charFormat().toImageFormat();
        cursor.setPosition(it->position + 1, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        if (cursor.block().text().trimmed().isEmpty() && cursor.block().next().isValid()) {
            cursor.select(QTextCursor::BlockUnderCursor);
            cursor.removeSelectedText();
        }
        QTextCursor at(heading.isValid() ? heading.next() : document.begin());
        QTextFrameFormat floating;
        floating.setPosition(QTextFrameFormat::FloatRight);
        floating.setWidth(sized.width());
        floating.setLeftMargin(10);
        floating.setBottomMargin(6);
        at.insertFrame(floating);
        at.insertImage(sized);
        if (heading.isValid()) {
            breakBefore.emplace_back(heading);
        }
    }

    // Headings: the targets of the Markdown's links (#anchor; GitHub numbers a repeated one), room
    // above, a chapter on a new page, a section with a map too.
    bool first = true;
    std::map<QString, int> anchors;
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        const int level = headingLevel(block);
        if (level < 1 || level > 6) {
            continue;
        }
        QString anchor = headingAnchor(block.text());
        const int seen = anchors[anchor]++;
        if (seen > 0) {
            anchor += QStringLiteral("-%1").arg(seen);
        }
        QTextCursor text(block);
        text.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        QTextCharFormat target;
        target.setAnchor(true);
        target.setAnchorNames({anchor});
        text.mergeCharFormat(target);
        if (level > 4) {
            continue;
        }
        QTextBlockFormat format = block.blockFormat();
        format.setTopMargin(kHeadingSpaceAbove[level]);
        format.setBottomMargin(4);
        const bool section = std::any_of(breakBefore.begin(), breakBefore.end(),
                                         [&](const QTextCursor& c) { return c.block() == block; });
        if (((level == 2 && !first) || section) && block != document.begin()) {   // no empty page 1
            format.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
        }
        if (level == 2) {
            first = false;
        }
        QTextCursor(block).setBlockFormat(format);
    }

    // Tables: one that runs over a page break and fits on a page starts on the next one.
    QAbstractTextDocumentLayout* layout = document.documentLayout();
    for (QTextFrame* frame : document.rootFrame()->childFrames()) {
        auto* table = qobject_cast<QTextTable*>(frame);
        if (!table) {
            continue;
        }
        const QRectF box = layout->frameBoundingRect(table);
        const double pageHeight = area.height();
        const int top = static_cast<int>(box.top() / pageHeight);
        const int bottom = static_cast<int>((box.bottom() - 1) / pageHeight);
        if (top != bottom && box.height() < pageHeight * 0.9) {
            QTextTableFormat format = table->format();
            format.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
            table->setFormat(format);
        }
    }

    QPdfWriter writer(file);
    writer.setPageLayout(page);
    writer.setResolution(300);
    writer.setCreator(QStringLiteral("PPUC config tool"));
    writer.setTitle(title);
    document.print(&writer);
    return QFileInfo(file).size() > 0;
}

} // namespace

bool exportProjectDocumentPdf(const model::Game& game, const std::string& path, const QString& file)
{
    const auto asset = std::find_if(game.assets().begin(), game.assets().end(),
                                    [&](const model::Asset& a) { return a.path == path; });
    const std::optional<std::string> bytes =
        asset != game.assets().end() ? project::readAsset(*asset) : std::nullopt;
    return bytes && writePdf(*bytes, DocumentPictures(game, path),
                             QFileInfo(fromUtf8(path)).completeBaseName(), file);
}

bool openProjectDocument(QWidget* parent, const model::Game& game, const std::string& path,
                         const QString& title)
{
    const auto asset = std::find_if(game.assets().begin(), game.assets().end(),
                                    [&](const model::Asset& a) { return a.path == path; });
    const std::optional<std::string> bytes =
        asset != game.assets().end() ? project::readAsset(*asset) : std::nullopt;
    if (!bytes) {
        return false;
    }
    if (QFileInfo(fromUtf8(path)).suffix().compare(QStringLiteral("md"), Qt::CaseInsensitive) != 0) {
        openExternally(path, *bytes);
        return true;
    }
    auto* window = new QDialog(parent);
    window->setObjectName(QStringLiteral("projectDocument"));
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowTitle(title.isEmpty() ? QFileInfo(fromUtf8(path)).fileName() : title);
    window->resize(820, 900);
    auto* layout = new QVBoxLayout(window);
    auto* text = new DocumentBrowser(game, path, window);
    text->setObjectName(QStringLiteral("documentText"));
    text->setOpenExternalLinks(true);
    text->setMarkdown(fromUtf8(*bytes));
    layout->addWidget(text, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, window);
    auto* external =
        buttons->addButton(QCoreApplication::translate("ProjectDocument", "Open in Default App"), QDialogButtonBox::ActionRole);
    external->setObjectName(QStringLiteral("openExternally"));
    const std::string copy = *bytes;
    QObject::connect(external, &QPushButton::clicked, window,
                     [path, copy] { openExternally(path, copy); });
    auto* pdf = buttons->addButton(QCoreApplication::translate("ProjectDocument", "Export PDF..."),
                                   QDialogButtonBox::ActionRole);
    pdf->setObjectName(QStringLiteral("exportPdf"));
    const DocumentPictures pictures(game, path);
    QObject::connect(pdf, &QPushButton::clicked, window, [window, pictures, copy] {
        const QString suggested =
            QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                .filePath(window->windowTitle() + QStringLiteral(".pdf"));
        const QString file = QFileDialog::getSaveFileName(
            window, QCoreApplication::translate("ProjectDocument", "Export PDF"), suggested,
            QCoreApplication::translate("ProjectDocument", "PDF (*.pdf)"));
        if (!file.isEmpty() && !writePdf(copy, pictures, window->windowTitle(), file)) {
            QMessageBox::warning(window, QCoreApplication::translate("ProjectDocument", "Export PDF"),
                                 QCoreApplication::translate("ProjectDocument", "The PDF could not be written."));
        }
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, window, &QDialog::close);
    layout->addWidget(buttons);
    window->show();
    return true;
}

} // namespace ppucconfig::app
