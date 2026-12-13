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
    // their paths in its game folder, and no music, which is the machine's. The project's
    // documents are on the page Manual and Sources (SourcesPage).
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
    // Opens the pack editor of an AltSound or PUP pack (app/PackEditor.h); what it changed is one
    // edit. A folder without the pack makes a new one there.
    void editPack(runtime::PackKind kind, const std::string& folder);
    // The pack editor's changed and added files as one edit.
    void applyPackFiles(const std::string& folder, std::vector<model::Asset> files);
    void removeFiles(const std::vector<std::string>& paths);

    [[nodiscard]] QTableWidget* musicTable() const { return m_music; }
    [[nodiscard]] QListWidget* fileList() const { return m_files; }
    [[nodiscard]] QListWidget* packList() const { return m_packs; }
    [[nodiscard]] QLabel* translitePreview(bool attract) const
    {
        return attract ? m_attractPreview : m_gamePreview;
    }

private:
    QWidget* createTransliteSlot(bool attract);
    QWidget* createMusic();
    QWidget* createFiles();
    QWidget* createPacks();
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
};

} // namespace ppucconfig::app
