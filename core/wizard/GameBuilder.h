#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "model/Game.h"
#include "wizard/DeviceData.h"
#include "wizard/HardwareAllocator.h"

namespace ppucconfig::wizard {

// The new game wizard's last step, as config-tool's GameBuilder.php and the preview of its
// GameWizardForm.php: a checked device list becomes a game whose components are what config-tool's
// content import (import/ContentImport.cpp) makes of the nodes config-tool's wizard creates, so a
// game made here and one made there and imported look the same.
//
// Nothing is decided here: numbers come from the parser, boards and pins from the allocator,
// power and pulse times from the platform defaults. The game is built in full, together with
// what the preview shows, and only becomes the open game when the user accepts it.

struct BuildOptions {
    // The JSON the device list was read from, kept on the game as "wizardSource" (config-tool's
    // field_wizard_source), so that the wizard can be run again on a corrected version.
    std::string sourceJson;
    // The location pages given with it: DiagramKind::key (switches, lamps, coils) to the file of
    // the picture (png, gif, jpg, jpeg or webp). Each becomes the asset
    // project/media/locations/<switches|lamps|solenoids>.<extension>.
    std::map<std::string, std::filesystem::path> locationPages;
};

struct BuildCounts {
    int boards = 0;
    int switches = 0;
    int outputs = 0;
    int ledStrings = 0;
    int leds = 0;
};

// A row of the preview's board allocation table.
struct BoardSummary {
    int number = 0;
    std::string description;
    int switches = 0;
    int outputs = 0;
    // The label of its LED string, or empty for none.
    std::string ledString;
};

// A row of the preview's flipper table: the button, the end-of-stroke switch and both windings
// must be on one board, so `boards` should hold exactly one number.
struct FlipperSummary {
    std::string name;
    int buttonSwitch = 0;
    std::vector<int> boards;
};

struct WizardBuild {
    model::Game game;
    Plan plan;
    BuildCounts counts;
    // "Dirty Harry (WPC) will be created with:"
    std::string heading;
    // "4 I/O boards", "10 switches", "7 PWM devices", "4 LED stripes", and for each location page
    // "the Switch Locations image, with its playfield corners" (or "without ...").
    std::vector<std::string> willCreate;
    std::vector<BoardSummary> boards;
    std::vector<FlipperSummary> flippers;
    // "Worth knowing": the allocation's notes, what the parser left out, the flipper windings'
    // protection, and what could not be done with the location pages.
    std::vector<std::string> notes;
    // heading, willCreate and notes as messages, for the window to translate.
    text::Message headingText;
    std::vector<text::Message> willCreateTexts;
    std::vector<text::Message> noteTexts;
};

[[nodiscard]] WizardBuild buildGame(const DeviceData& devices, const BuildOptions& options = {});

} // namespace ppucconfig::wizard
