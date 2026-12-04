#pragma once

#include <QWidget>

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "edit/History.h"
#include "model/Game.h"
#include "runtime/Library.h"
#include "runtime/Packs.h"

class QLabel;
class QListWidget;
class QTableWidget;

namespace ppucconfig::app {

// The files of the game folder the tool does not generate: the translite for the game and for
// attract mode with a preview, the music with the titles and credits ppuc's song chooser shows
// (music/tracks.yaml), and every other file (ROMs, colorizations, packs) to add, remove or save.
// Every change is an edit command, so it can be undone, and goes into the project on save.
class MediaPage : public QWidget {
    Q_OBJECT

public:
    // `variantId` empty: the machine's files; else the variant's own (runtime/Variants.h), with
    // their paths in its game folder, and no music or documents, which are the machine's.
    MediaPage(const model::Game* game, std::function<void(edit::Command)> handler,
              QWidget* parent = nullptr, std::string variantId = {});

    // The translite file for the game (attract: for attract mode), as ppuc looks for it.
    [[nodiscard]] static std::optional<std::string> translitePath(const model::Game& game,
                                                                  bool attract);
    // What the buttons do, for the tests too.
    bool setTranslite(bool attract, const std::filesystem::path& file);
    // The same from the project's library (runtime/Library.h): its file used here as well.
    bool setTranslite(bool attract, const runtime::LibraryEntry& entry);
    bool addPack(runtime::PackKind kind, const runtime::LibraryEntry& entry);
    bool addMusic(const runtime::LibraryEntry& entry);
    void removeTranslite(bool attract);
    bool addMusic(const std::vector<std::filesystem::path>& files);
    // Files relative to music/.
    void removeMusic(const std::vector<std::string>& files);
    void setMusicTitle(const std::string& file, const QString& title);
    void setMusicAttribution(const std::string& file, const QString& attribution);
    bool addFile(const std::filesystem::path& file, const std::string& path);
    // Adds an AltSound or PUP pack from a zip or a folder, replacing the one in its folder.
    bool addPack(runtime::PackKind kind, const std::filesystem::path& zip);
    void removePack(const std::string& folder);
    // Manuals and other documents of the project (project/media/manuals/), never in the game
    // folder.
    bool addDocument(const std::filesystem::path& file);
    void openDocument(const std::string& path);
    void removeFiles(const std::vector<std::string>& paths);

    [[nodiscard]] QTableWidget* musicTable() const { return m_music; }
    [[nodiscard]] QListWidget* fileList() const { return m_files; }
    [[nodiscard]] QListWidget* packList() const { return m_packs; }
    [[nodiscard]] QListWidget* documentList() const { return m_documents; }
    [[nodiscard]] QLabel* translitePreview(bool attract) const
    {
        return attract ? m_attractPreview : m_gamePreview;
    }

private:
    QWidget* createTransliteSlot(bool attract);
    QWidget* createMusic();
    QWidget* createFiles();
    QWidget* createPacks();
    QWidget* createDocuments();
    void fillMusic();
    void fillFiles();
    void editAttribution(int row);
    void listen(int row);
    void chooseFileToAdd();
    void saveSelectedFile();
    [[nodiscard]] std::vector<std::string> selectedMusic() const;
    [[nodiscard]] value::Value musicList() const;
    void emitEdit(edit::Command command);
    // The files this page shows: the machine's, or the variant's own at their paths in its game
    // folder; and an edit of one of them, where it is kept.
    [[nodiscard]] const std::vector<model::Asset>& ownAssets() const { return m_view.assets(); }
    [[nodiscard]] edit::Command setOwnAsset(const std::string& path,
                                            std::optional<model::Asset> asset) const;
    [[nodiscard]] std::string rom() const;

    const model::Game* m_game;
    std::string m_variantId;
    // Where the page's files are kept: "" for the machine, the variant's folder of project media.
    std::string m_prefix;
    // The page's files and, for a variant, its ROM, as a game of their own (for the packs).
    model::Game m_view;
    std::function<void(edit::Command)> m_handler;
    bool m_filling = false;

    QLabel* m_gamePreview = nullptr;
    QLabel* m_attractPreview = nullptr;
    QTableWidget* m_music = nullptr;
    QListWidget* m_files = nullptr;
    QListWidget* m_packs = nullptr;
    QListWidget* m_documents = nullptr;
};

} // namespace ppucconfig::app
