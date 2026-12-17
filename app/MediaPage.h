#pragma once

#include <QWidget>

#include <filesystem>
#include <functional>
#include <optional>
#include <set>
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

// The files of the game folder the tool does not generate. A variant's page: the translite for the
// game and for attract mode with a preview, the music with the titles and credits ppuc's song
// chooser shows (music/tracks.yaml), the packs and every other file (ROMs, colorizations) to add,
// remove or save; the machine's shared files it takes are among them, and removing one leaves it
// out of this variant only (runtime::kExcludeFiles). The machine's page: the shared files every
// variant takes. Every change is an edit command, so it can be undone, and goes into the project
// on save.
class MediaPage : public QWidget {
    Q_OBJECT

public:
    // `variantId` empty: the machine's shared files; else the variant's (runtime/Variants.h): its
    // own and the shared ones it takes, with their paths in its game folder. The project's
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
    // A variant's: shared files of the machine it leaves out again, or takes again.
    void takeAgain(const std::vector<std::string>& paths);

    [[nodiscard]] QTableWidget* musicTable() const { return m_music; }
    [[nodiscard]] QListWidget* fileList() const { return m_files; }
    [[nodiscard]] QListWidget* packList() const { return m_packs; }
    [[nodiscard]] QListWidget* leftOutList() const { return m_leftOut; }
    [[nodiscard]] QLabel* translitePreview(bool attract) const
    {
        return attract ? m_attractPreview : m_gamePreview;
    }

private:
    QWidget* createTransliteSlot(bool attract);
    QWidget* createMusic();
    QWidget* createFiles();
    QWidget* createPacks();
    QWidget* createLeftOut();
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
    // Takes files out of the page's: the page's own go; on a variant's page, a shared file of
    // the machine is left out of the variant.
    [[nodiscard]] std::vector<edit::Command> removing(const std::vector<std::string>& paths) const;
    // A variant's list of shared files it leaves out, with `paths` added (leave) or taken off.
    [[nodiscard]] edit::Command excluding(const std::vector<std::string>& paths, bool leave) const;
    // Who holds the music list: the variant, or on the machine's page the machine.
    [[nodiscard]] std::string musicOwner() const;
    [[nodiscard]] std::string rom() const;

    const model::Game* m_game;
    std::string m_variantId;
    // Where the page's files are kept: "" for the machine, the variant's folder of project media.
    std::string m_prefix;
    // The page's files and, for a variant, its ROM, as a game of their own (for the packs).
    model::Game m_view;
    // A variant's page: which of its files are its own, which the machine's shared ones, and the
    // shared files it leaves out.
    std::set<std::string> m_own;
    std::set<std::string> m_shared;
    std::set<std::string> m_excluded;
    std::function<void(edit::Command)> m_handler;
    bool m_filling = false;

    QLabel* m_gamePreview = nullptr;
    QLabel* m_attractPreview = nullptr;
    QTableWidget* m_music = nullptr;
    QListWidget* m_files = nullptr;
    QListWidget* m_packs = nullptr;
    QListWidget* m_leftOut = nullptr;
};

} // namespace ppucconfig::app
