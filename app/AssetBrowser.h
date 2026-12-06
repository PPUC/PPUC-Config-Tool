#pragma once

#include <QDialog>
#include <QWidget>

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "model/Game.h"
#include "runtime/Library.h"

class QAudioOutput;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QMediaPlayer;
class QPushButton;
class QStackedWidget;
class QVideoWidget;
class QBuffer;
class QPdfDocument;
class QPdfView;

namespace ppucconfig::app {

class ZoomBar;
class ZoomPicture;

// The project's library (runtime/Library.h) as a grid of thumbnails, filtered by type and name,
// with a preview of what is chosen: a picture, a video or a sound played in place (Qt
// Multimedia), a pack's files, each of them to preview too.
class AssetBrowser : public QWidget {
    Q_OBJECT

public:
    // `types` empty: every type.
    AssetBrowser(const model::Game* game, std::vector<runtime::AssetType> types,
                 QWidget* parent = nullptr);
    ~AssetBrowser() override;

    [[nodiscard]] std::optional<runtime::LibraryEntry> current() const;
    [[nodiscard]] QListWidget* grid() const { return m_grid; }
    [[nodiscard]] QLabel* details() const { return m_details; }
    // The preview of a picture, zoomable.
    [[nodiscard]] ZoomPicture* picturePreview() const { return m_zoomPicture; }
    // Whether a PDF is shown in place (Qt PDF is built in).
    [[nodiscard]] bool showsPdf() const;
    void selectEntry(const std::string& id);

    [[nodiscard]] static QString typeName(runtime::AssetType type);
    // Who uses an entry, said for people: "Translite of Trinity", "Slide How to play".
    [[nodiscard]] static QString usage(const model::Game& game, const runtime::LibraryEntry& entry);

Q_SIGNALS:
    void activated(const runtime::LibraryEntry& entry);
    void currentChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void fill();
    void preview();
    void previewFile(const std::string& path);
    void stop();
    // Zooms the picture or the PDF shown: by a factor, 0 for the whole of it.
    void zoomBy(double factor);
    [[nodiscard]] QIcon iconOf(const runtime::LibraryEntry& entry);

    const model::Game* m_game;
    std::vector<runtime::AssetType> m_types;
    std::vector<runtime::LibraryEntry> m_entries;
    std::map<std::string, QIcon> m_thumbnails;
    QComboBox* m_filter = nullptr;
    QLineEdit* m_search = nullptr;
    QListWidget* m_grid = nullptr;
    QStackedWidget* m_preview = nullptr;
    QLabel* m_picture = nullptr;
    ZoomPicture* m_zoomPicture = nullptr;
    ZoomBar* m_zoomBar = nullptr;
    QPdfView* m_pdfView = nullptr;
    QPdfDocument* m_pdf = nullptr;
    QBuffer* m_pdfBuffer = nullptr;
    QVideoWidget* m_video = nullptr;
    QListWidget* m_packFiles = nullptr;
    QWidget* m_controls = nullptr;
    QPushButton* m_play = nullptr;
    QLabel* m_details = nullptr;
    QMediaPlayer* m_player = nullptr;
    QAudioOutput* m_audio = nullptr;
};

// The library as a choice, for a form's file: an entry of the given types, or a file from the
// disk instead.
class AssetPicker : public QDialog {
    Q_OBJECT

public:
    AssetPicker(const model::Game* game, std::vector<runtime::AssetType> types,
                const QString& title, const QString& fileFilter, QWidget* parent = nullptr);

    [[nodiscard]] std::optional<runtime::LibraryEntry> entry() const { return m_entry; }
    [[nodiscard]] std::optional<std::filesystem::path> file() const { return m_file; }
    [[nodiscard]] AssetBrowser* browser() const { return m_browser; }

    // Asks; nothing when cancelled. Exactly one of the two is set.
    struct Choice {
        std::optional<runtime::LibraryEntry> entry;
        std::optional<std::filesystem::path> file;
    };
    [[nodiscard]] static Choice choose(const model::Game* game,
                                       std::vector<runtime::AssetType> types, const QString& title,
                                       const QString& fileFilter, QWidget* parent);

private:
    AssetBrowser* m_browser = nullptr;
    std::optional<runtime::LibraryEntry> m_entry;
    std::optional<std::filesystem::path> m_file;
};

} // namespace ppucconfig::app
