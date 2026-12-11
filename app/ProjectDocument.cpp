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
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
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

// The PDF of a Markdown document: A4, the pictures fitted to the page.
bool writePdf(const std::string& markdown, DocumentPictures pictures, const QString& title,
              const QString& file)
{
    // A4 with 18 mm margins, laid out in points: the text and the pictures in one scale.
    const QPageLayout page(QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(18, 18, 18, 18),
                           QPageLayout::Millimeter);
    const QSizeF area = page.paintRect(QPageLayout::Point).size();
    PrintDocument document(std::move(pictures));
    QFont font = document.defaultFont();
    font.setPointSizeF(10);
    document.setDefaultFont(font);
    document.setMarkdown(fromUtf8(markdown));
    document.setPageSize(area);
    // A picture fits the page: at most its width and 60 % of its height, centred.
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.charFormat().isImageFormat()) {
                continue;
            }
            QTextImageFormat format = fragment.charFormat().toImageFormat();
            const QImage image = document.resource(QTextDocument::ImageResource, QUrl(format.name())).value<QImage>();
            if (image.isNull()) {
                continue;
            }
            const double scale = std::min({area.width() / image.width(), area.height() * 0.6 / image.height(), 1.0});
            format.setWidth(image.width() * scale);
            format.setHeight(image.height() * scale);
            QTextCursor cursor(&document);
            cursor.setPosition(fragment.position());
            cursor.setPosition(fragment.position() + fragment.length(), QTextCursor::KeepAnchor);
            cursor.setCharFormat(format);
            QTextBlockFormat centred = block.blockFormat();
            centred.setAlignment(Qt::AlignHCenter);
            cursor.setBlockFormat(centred);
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
