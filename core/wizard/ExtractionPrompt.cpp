#include "wizard/ExtractionPrompt.h"

#include <cstdio>

#include "wizard/Platform.h"
#include "wizard/PlayfieldDiagram.h"

namespace ppucconfig::wizard {

namespace {

std::string joined(const std::vector<std::string>& items, const std::string& separator)
{
    std::string text;
    for (std::size_t i = 0; i < items.size(); ++i) {
        text += (i == 0 ? "" : separator) + items[i];
    }
    return text;
}

std::string intro(const std::string& platform)
{
    return "You are transcribing pages from a pinball machine's operator manual into JSON.\n"
           "The machine is a " +
           platform +
           " game and the JSON will be used to build its controller\n"
           "configuration, so accuracy matters more than completeness.\n"
           "\n"
           "I have attached scans of:\n"
           "  " +
           joined(requiredPages(), "\n  ") +
           "\n"
           "and, if available:\n"
           "  " +
           joined(optionalPages(), "\n  ") +
           "\n"
           "\n"
           "The first three carry the numbers and are what you need. The location pages are\n"
           "playfield diagrams with numbered callouts; they only add positions, and plenty of\n"
           "manuals do not have them. When they are attached I also need to know where the\n"
           "playfield is on each of them, so that the positions can be drawn on the scan.\n"
           "\n"
           "Reply with the JSON document and nothing else - no explanation, no code fence.";
}

std::string format()
{
    std::vector<std::string> kinds;
    for (const DiagramKind& kind : diagramKinds()) {
        kinds.push_back(kind.key);
    }
    std::vector<std::string> corners;
    for (const CornerName& corner : cornerNames()) {
        corners.push_back(corner.name);
    }
    return "FORMAT\n"
           "\n"
           "{\n"
           "  \"game\":     { \"title\": ..., \"platform\": ..., \"rom\": ... },\n"
           "  \"switches\": [ { \"number\", \"description\", and optionally \"opto\", \"direct\",\n"
           "                  \"button\", \"location\", \"position\" } ],\n"
           "  \"coils\":    [ { \"number\", \"description\", \"class\", and optionally \"type\",\n"
           "                  \"location\", \"fastFlipSwitch\", \"endSwitches\",\n"
           "                  \"holdWinding\", \"held\", \"voltage\", \"position\" } ],\n"
           "  \"flippers\": [ { \"name\", \"powerCoil\", \"holdCoil\" } ],\n"
           "  \"flashers\": [ { \"number\", \"description\", and optionally \"location\", "
           "\"position\", \"leds\" } ],\n"
           "  \"lamps\":    [ { \"number\", \"description\", and optionally \"location\", "
           "\"position\" } ],\n"
           "  \"gi\":       [ { \"number\", \"description\", and optionally \"location\", "
           "\"position\" } ],\n"
           "  \"diagrams\": { optionally \"" +
           joined(kinds, "\", \"") +
           "\", each with the corners\n"
           "                \"" +
           joined(corners, "\", \"") +
           "\" }\n"
           "}\n"
           "\n"
           "Use no keys other than these. An unknown key is rejected rather than ignored.";
}

// Which "diagrams" key belongs to which page, one per line.
std::string diagramKeys()
{
    std::string lines;
    for (const DiagramKind& kind : diagramKinds()) {
        char line[128];
        std::snprintf(line, sizeof(line), "  %-10s = %s\n",
                      ("\"" + std::string(kind.key) + "\"").c_str(), kind.page);
        lines += line;
    }
    return lines;
}

// Which playfield position each corner is, one per line.
std::string cornerLines()
{
    std::string lines;
    for (const CornerName& corner : cornerNames()) {
        char line[128];
        std::snprintf(line, sizeof(line), "  %-14s = playfield x %d, y %d\n",
                      ("\"" + std::string(corner.name) + "\"").c_str(),
                      static_cast<int>(corner.playfield.x), static_cast<int>(corner.playfield.y));
        lines += line;
    }
    return lines;
}

std::string rules(const std::string& platform)
{
    std::vector<std::string> direct;
    for (const auto& [number, name] : directSwitches(platform)) {
        direct.push_back(std::to_string(number) + " = " + name);
    }

    const std::vector<std::string> list = {
        "The numbers are the manual's own. A switch or lamp in a matrix is the number\n"
        "printed in its cell, which is column x 10 + row. A coil is its solenoid number.\n"
        "Do not renumber anything." +
            std::string(platform == "WPC"
                            ? "\n"
                              "If the schematics show a WPC-95 board set (\"WPC '95 Power\n"
                              "Driver\", \"Audio Visual Board\"), \"platform\" is \"WPC-95\": its\n"
                              "solenoids 37 to 40 are that board's own, on older games they are\n"
                              "an 8-driver board's."
                            : ""),

        "Leave out every row the manual marks \"Not Used\", and leave out a switch called\n"
        "\"Always Closed\" - it exists for the original CPU and is not needed here.",

        "Never invent a value. If a cell is illegible or you are unsure, leave that entry\n"
        "out completely rather than guessing. Forty correct switches are worth more than\n"
        "forty-five with two wrong ones, which would be wired to the wrong hardware.",

        "Switch matrix cells marked as optos - usually shaded, with a legend saying so -\n"
        "get \"opto\": true. Troughs, poppers and ramp-make switches are typically optos.",

        std::string("\"class\" comes from the solenoid table's own type column:\n"
                    "  High Power   -> \"") +
            kClassHighPower +
            "\"\n"
            "  Low Power    -> \"" +
            kClassLowPower +
            "\"\n"
            "  Gen. Purpose -> \"" +
            kClassGeneralPurpose +
            "\"\n"
            "It sets the drive power, so do not guess it. Leave the coil out if the column\n"
            "is unreadable.",

        "Flashers are not coils. Any solenoid row whose type is Flasher goes in\n"
        "\"flashers\", keyed by its solenoid number. They are driven as LEDs here, not as\n"
        "PWM outputs, 3 per flasher unless the entry gives \"leds\". Leave \"leds\" out; it\n"
        "is for the author to set from the machine. A flasher on an auxiliary driver board\n"
        "(WPC's 8-driver board, 37-44) keeps the manual's number too.\n"
        "Some games put a coil on a flasher driver: a gate or an eject whose row says\n"
        "Flasher but whose part number column names a coil (\"AE-26-1200\", \"A-14406\")\n"
        "rather than a bulb (\"#89\", \"#906\"). That row is a coil, in \"coils\", with\n"
        "\"class\": \"" + std::string(kClassGeneralPurpose) + "\".",

        "A motor - a gun, a cannon, a rotating assembly - is a coil with \"type\": \"motor\".\n"
        "Do not give it \"endSwitches\". Its position switches (\"Gun Position\" and the\n"
        "like) belong in the switch list like any other: the ROM reads them and stops the\n"
        "motor itself. An end switch would stop it on the board as well, and a motor\n"
        "parked on that switch could then never be started again. Where the manual gives\n"
        "a motor's voltage (\"12V\", \"20V\"), put it in \"voltage\" as a number; leave it\n"
        "out otherwise.",

        "A diverter, a gate, a lock-up or post pin - a coil the game keeps energised for a\n"
        "while rather than pulsing - gets \"held\": true. Not a trap door with a hold\n"
        "winding of its own (\"holdWinding\"), not a flipper, not a motor.",

        "If two solenoid rows drive one device as a power and a hold winding - the same\n"
        "coil part number, named \"... High\" and \"... Hold\" - put \"holdWinding\": true on\n"
        "the hold one. Flippers are the exception: they go in \"flippers\" instead.",

        "Flippers come from the solenoid table's flipper block, which lists them as pairs.\n"
        "Each entry has a \"name\" saying where the flipper sits (\"Upper Left\") and its\n"
        "two coil numbers, \"powerCoil\" and \"holdCoil\". The tool knows the driver channel\n"
        "from the coil numbers; a flipper may sit elsewhere than its channel's name says.\n"
        "Use the numbers printed in the table, as everywhere else. Where the ROM drives a\n"
        "winding on a different number, the tool converts it.\n"
        "List both windings in \"coils\" as well, the power winding \"" +
            std::string(kClassHighPower) + "\" and the hold\n"
        "winding \"" + std::string(kClassLowPower) + "\".\n"
        "A pair of the flipper block that drives something else - a post, an eject on an\n"
        "unused flipper channel - is no flipper: put its rows in \"coils\" only, the power\n"
        "row \"" + std::string(kClassHighPower) + "\" and the hold row \"" +
            std::string(kClassLowPower) + "\", and leave it out of \"flippers\".\n"
        "Do not create flipper button or end-of-stroke switches - the tool creates those\n"
        "itself, with the numbers the ROM expects. Be careful here: the flipper column\n"
        "printed beside the switch matrix is often a generic template listing flippers the\n"
        "game does not have. Trust the solenoid table.",

        "Dedicated or direct switches - the coin door and service buttons, usually a\n"
        "separate column beside the matrix - get \"direct\": true. On " +
            platform +
            " they must\n"
            "have these numbers:\n" +
            (direct.empty() ? std::string("  (unknown for this platform - leave them out)")
                            : "  " + joined(direct, "\n  ")),

        "\"location\" is \"cabinet\" or \"backbox\" for anything not on the playfield; omit it\n"
        "otherwise, since playfield is the default. The start button, buy-in button, tilt\n"
        "switches and coin door switches are in the cabinet even when they appear in the\n"
        "matrix. The knocker and backbox illumination are backbox. The solenoid table's\n"
        "connection columns (PLAYFIELD / BACKBOX / CABINET) tell you which for coils.",

        "Positions, only if the location pages are attached:\n"
        "  \"position\": { \"x\": 0.42, \"y\": 0.71 }\n"
        "x runs left to right and y from the flipper end upwards, each as a fraction of\n"
        "the playfield from 0 to 1. Read them off the callout on the diagram; approximate\n"
        "is fine, and omit the position for anything you cannot place. Do not guess a\n"
        "position from a device's name.",

        "The playfield, for positions, is the rectangular board itself: inside the cabinet\n"
        "side rails, from the edge below the flippers and outhole to the edge behind the\n"
        "top arch. Not the page: margins, title, legend, callout numbers and any cabinet\n"
        "or backbox drawing are outside it. Use the same outline on every location page.",

        "\"diagrams\", only if the location pages are attached: for each page, where the\n"
        "four corners of that playfield outline are on the scan.\n" +
            diagramKeys() +
            "Each corner is { \"x\", \"y\" } as a fraction of the image, 0,0 at the image's top\n"
            "left and 1,1 at its bottom right. The corners are named by playfield position,\n"
            "not by where they are on the page:\n" +
            cornerLines() +
            "Give all four independently - a scan may be skewed, rotated or printed sideways,\n"
            "so do not assume an upright rectangle. If an edge is cut off by the page,\n"
            "estimate where it would be. Leave a page out if it shows no playfield outline.\n"
            "Check yourself before answering: take three devices spread across a page, work\n"
            "out where their positions land between your corners, and correct the corners if\n"
            "any lands visibly off its callout.",
    };

    // A hanging indent, so that a rule that wraps still reads as one rule.
    std::string text = "RULES\n\n";
    for (std::size_t index = 0; index < list.size(); ++index) {
        const std::string& rule = list[index];
        char number[16];
        std::snprintf(number, sizeof(number), "%2d. ", static_cast<int>(index + 1));
        std::string numbered = number;
        std::size_t start = 0;
        bool first = true;
        while (true) {
            const std::size_t end = rule.find('\n', start);
            const std::string line =
                rule.substr(start, end == std::string::npos ? std::string::npos : end - start);
            numbered += (first ? "" : "\n    ") + line;
            first = false;
            if (end == std::string::npos) {
                break;
            }
            start = end + 1;
        }
        text += (index == 0 ? "" : "\n\n") + numbered;
    }
    return text;
}

std::string example()
{
    return R"(EXAMPLE OF THE SHAPE

{
  "game": { "title": "Dirty Harry", "platform": "WPC", "rom": "dh_lx2" },
  "switches": [
    { "number": 11, "description": "Gun Handle Trigger", "position": { "x": 0.5, "y": 0.3 } },
    { "number": 31, "description": "Trough Jam", "opto": true },
    { "number": 13, "description": "Start Button", "location": "cabinet", "button": true },
    { "number": 61, "description": "Left Slingshot" },
    { "number": 76, "description": "Gun Position" },
    { "number": 77, "description": "Gun Lockup" },
    { "number": 5,  "description": "Service Credit/Escape", "direct": true }
  ],
  "coils": [
    { "number": 1,  "description": "Ball Release", "class": "highPower" },
    { "number": 7,  "description": "Knocker", "class": "highPower", "location": "backbox" },
    { "number": 9,  "description": "Left Slingshot", "class": "lowPower", "fastFlipSwitch": 61 },
    { "number": 16, "description": "Trap Door Hold", "class": "lowPower", "holdWinding": true },
    { "number": 20, "description": "Gun Motor", "class": "lowPower", "type": "motor" },
    { "number": 29, "description": "Lower Right Flipper Power", "class": "highPower" },
    { "number": 30, "description": "Lower Right Flipper Hold", "class": "lowPower" }
  ],
  "flippers": [
    { "name": "Lower Right", "powerCoil": 29, "holdCoil": 30 }
  ],
  "flashers": [ { "number": 17, "description": "Headquarters" } ],
  "lamps": [
    { "number": 11, "description": "Left Rollover", "position": { "x": 0.36, "y": 0.88 } },
    { "number": 88, "description": "Start Button", "location": "cabinet" }
  ],
  "gi": [ { "number": 1, "description": "Right String" } ],
  "diagrams": {
    "switches": {
      "flipperLeft":  { "x": 0.21, "y": 0.93 },
      "flipperRight": { "x": 0.78, "y": 0.93 },
      "farRight":     { "x": 0.79, "y": 0.08 },
      "farLeft":      { "x": 0.22, "y": 0.08 }
    }
  }
})";
}

} // namespace

const std::vector<std::string>& requiredPages()
{
    static const std::vector<std::string> pages = {"Switch Matrix", "Lamp Matrix",
                                                   "Solenoid/Flashlamp Table"};
    return pages;
}

const std::vector<std::string>& optionalPages()
{
    static const std::vector<std::string> pages = [] {
        std::vector<std::string> list;
        for (const DiagramKind& kind : diagramKinds()) {
            list.push_back(kind.page);
        }
        return list;
    }();
    return pages;
}

std::string extractionPrompt(const std::string& platform)
{
    return intro(platform) + "\n\n" + format() + "\n\n" + rules(platform) + "\n\n" + example() +
           "\n";
}

} // namespace ppucconfig::wizard
