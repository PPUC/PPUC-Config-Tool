#include "ProjectDocument.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QPushButton>
#include <QStandardPaths>
#include <QTextBrowser>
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

// The document's view. A picture the Markdown names by a relative path ("handbook/map.png") is
// read from the project's files beside the document, as the document itself is.
class DocumentBrowser : public QTextBrowser {
public:
    DocumentBrowser(const model::Game& game, const std::string& path, QWidget* parent)
        : QTextBrowser(parent),
          m_folder(QFileInfo(fromUtf8(path)).path())
    {
        const std::string prefix = toUtf8(m_folder) + "/";
        for (const model::Asset& asset : game.assets()) {
            if (asset.path.rfind(prefix, 0) == 0) {
                m_assets.push_back(asset);
            }
        }
    }

protected:
    QVariant loadResource(int type, const QUrl& name) override
    {
        if (type == QTextDocument::ImageResource && name.isRelative() && name.scheme().isEmpty()) {
            const std::string path =
                toUtf8(QDir::cleanPath(m_folder + QLatin1Char('/') + name.path()));
            const auto asset = std::find_if(m_assets.begin(), m_assets.end(),
                                            [&](const model::Asset& a) { return a.path == path; });
            if (asset != m_assets.end()) {
                if (const std::optional<std::string> bytes = project::readAsset(*asset)) {
                    QImage image;
                    if (image.loadFromData(reinterpret_cast<const uchar*>(bytes->data()),
                                           static_cast<int>(bytes->size()))) {
                        return image;
                    }
                }
            }
        }
        return QTextBrowser::loadResource(type, name);
    }

private:
    QString m_folder;
    std::vector<model::Asset> m_assets;
};

} // namespace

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
    QObject::connect(buttons, &QDialogButtonBox::rejected, window, &QDialog::close);
    layout->addWidget(buttons);
    window->show();
    return true;
}

} // namespace ppucconfig::app
