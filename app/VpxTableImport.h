#pragma once

#include <QColor>
#include <QDialog>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "edit/History.h"
#include "model/Game.h"
#include "vpx/TableImport.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QTableWidget;

namespace ppucconfig::app {

// Playfield -> From VPX Table...: the playfield picture and the devices' positions of a finished
// Visual Pinball X table (vpx/TableImport.h). VPX unpacks the table into a temporary folder
// (-Convert, the VPX of Settings -> Run); the dialog shows what the table has for each device of
// the game, where it is now and where the table has it, and takes what is ticked as one step.
//
// The picture is the machine's (playfield/playfield.png in every game folder) or a variant's own
// (the same place under its files), so that a variant with art of its own, Trinity on Dirty
// Harry's playfield, shows its own in its tests. The positions are the machine's.
class VpxTableImportDialog : public QDialog {
    Q_OBJECT

public:
    // `variantId`: the picture is the variant's, chosen first; empty: the machine's.
    VpxTableImportDialog(const model::Game* game, vpx::UnpackedTable table, QString tableFile,
                         QWidget* parent = nullptr, const std::string& variantId = {});

    // What to do: the picture and the positions ticked, one step. Empty when nothing is chosen.
    [[nodiscard]] edit::Command command() const;
    // Where the picture goes; empty when the table has none.
    [[nodiscard]] std::string picturePath() const;

    [[nodiscard]] QTableWidget* devices() const { return m_devices; }
    [[nodiscard]] QComboBox* pictureTarget() const { return m_target; }
    [[nodiscard]] QCheckBox* takePositions() const { return m_positions; }
    // The GI: a GI string of the game for each of the table's strings (0: not taken), and its
    // bulbs, ticked unless they are an effect; each bulb ticked goes to a GI LED of that string.
    [[nodiscard]] QTableWidget* giBulbs() const { return m_gi; }
    [[nodiscard]] QComboBox* giString(int group) const;
    // The table's devices the game has not (vpx::newDevices()): a row each, ticked to be created,
    // its name in the second column to change.
    [[nodiscard]] QTableWidget* newDevices() const { return m_create; }
    // A kind's rows ticked or not, all at once.
    [[nodiscard]] QCheckBox* createKind(vpx::DeviceKind kind) const;
    // What Take Over creates: the rows ticked, with their names as they stand.
    [[nodiscard]] std::vector<vpx::NewDevice> devicesToCreate() const;
    // What the GI LEDs get: their ID and position, as the ticks and strings stand.
    [[nodiscard]] const std::vector<vpx::GiPlacement>& giPlacements() const { return m_giPlacements; }

    // Above this distance (vpx::distance()) a device is not ticked: more likely a wrong match
    // than a moved device.
    static constexpr double kSuspicious = 0.12;

private:
    const model::Game* m_game;
    vpx::UnpackedTable m_table;
    std::vector<vpx::Placement> m_placements;
    QComboBox* m_target = nullptr;
    QCheckBox* m_positions = nullptr;
    QTableWidget* m_devices = nullptr;
    QTableWidget* m_gi = nullptr;
    QTableWidget* m_create = nullptr;
    std::vector<vpx::NewDevice> m_new;
    std::vector<std::pair<vpx::DeviceKind, QCheckBox*>> m_createKinds;
    QLabel* m_notes = nullptr;
    QStringList m_noteLines;
    void updateNotes();
    QLabel* m_giNotes = nullptr;
    std::vector<QComboBox*> m_giStrings;
    std::vector<vpx::GiPlacement> m_giPlacements;
    // The GI bulbs' rows: their group and index there.
    std::vector<std::pair<std::size_t, std::size_t>> m_giRows;
    void updateGi();
};

// The playfield picture of a table's file: read, at most kMaxPictureHeight high, as PNG. Nothing
// when it cannot be read.
inline constexpr int kMaxPictureHeight = 2048;
[[nodiscard]] std::optional<std::string> playfieldPng(const std::filesystem::path& file);
// The playfield of the table seen from above without its art, as PNG, as large as
// playfieldPng(): plywood, the holes (where the picture is transparent) dark, the inserts light.
// Shown mirrored, it is the playfield from below (vpx::undersidePicture()). Nothing when the
// table has no picture.
[[nodiscard]] std::optional<std::string> undersidePng(const vpx::UnpackedTable& table);
// The plywood's colour, also of an underside without holes and inserts.
[[nodiscard]] QColor plywoodColor();

// Asks for a .vpx, has VPX unpack it and reads it; nothing (after telling why) when that fails or
// is cancelled. `tableFile` receives the table chosen.
[[nodiscard]] std::optional<vpx::UnpackedTable> chooseAndReadTable(QWidget* parent,
                                                                   QString* tableFile);

// Has VPX unpack the table file and reads it, as chooseAndReadTable() after the choice.
[[nodiscard]] std::optional<vpx::UnpackedTable> readTableFile(QWidget* parent, const QString& file);

// The table the project has for a playfield, the first of: the variant's field vpxTable, the
// variant's <Table>.vpx in its table folder, the machine's field vpxTable, and for the machine's
// playfield (empty `variantId`) the table of a variant that shows it (has no playfield picture of
// its own). Nothing when there is none on disk.
[[nodiscard]] std::optional<std::filesystem::path> knownTable(const model::Game& game,
                                                              const std::string& variantId);

// A table field's path (vpxTable): relative to the project folder, resolved against it; nothing
// when the field is empty.
[[nodiscard]] std::optional<std::filesystem::path> tableFieldPath(const model::Component& component);
// The value a table field takes for the file: relative to the project folder where the file lies
// in it (a copy in the project, project::copyTableIntoProject()), else absolute.
[[nodiscard]] std::string tableFieldValue(const std::filesystem::path& file);

// The whole of From VPX Table...: choose, unpack, the dialog, the step. `picture` receives the
// picture's path when one was taken.
// With `table`, that table without asking; else a file is asked for.
bool importVpxTable(const model::Game* game, const std::function<void(edit::Command)>& handler,
                    QWidget* parent, const std::string& variantId = {},
                    std::string* picture = nullptr,
                    const std::optional<std::filesystem::path>& table = std::nullopt);

} // namespace ppucconfig::app
