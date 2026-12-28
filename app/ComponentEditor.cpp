#include "ComponentEditor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QSettings>
#include <QTabWidget>
#include <QSplitter>
#include <QStandardPaths>
#include <QDir>
#include <QApplication>
#include <QFileInfo>
#include <QFileDialog>
#include <QMessageBox>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextBrowser>
#include <QToolButton>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cctype>
#include <array>
#include <map>

#include "AssetBrowser.h"
#include "FieldWidgets.h"
#include "LuaEditor.h"
#include "LuaLanguageServer.h"
#include "Run.h"
#include "MediaPage.h"
#include "PlayfieldPage.h"
#include "SlideEditor.h"
#include "AddressSwitchView.h"
#include "BoardPicture.h"
#include "MainWindow.h"
#include "VpxTableImport.h"
#include "model/BoardHardware.h"
#include "LedEffectPreview.h"
#include "BlocklyEditor.h"
#include "BlocklyLua.h"
#include "BlocklyRules.h"
#include "ScoreboardPage.h"
#include "ProjectDocument.h"
#include "SourcesPage.h"
#include "Translations.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "io/Zip.h"
#include "lsp/LuaWorkspace.h"
#include "model/BoardTypes.h"
#include "model/IniKeys.h"
#include "model/IniPages.h"
#include "model/IniTiers.h"
#include "model/Lamps.h"
#include "model/Platforms.h"
#include "model/Schema.h"
#include "model/Sources.h"
#include "project/AssetFields.h"
#include "project/KitAddons.h"
#include "project/TableFolder.h"
#include "runtime/RuntimePart.h"
#include "runtime/Handbooks.h"
#include "runtime/Variants.h"
#include "runtime/Wiring.h"
#include "validate/Checklist.h"

namespace ppucconfig::app {

using model::Component;
using model::ComponentKind;
using model::FieldSpec;
using model::FieldType;
using value::Value;

namespace {

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

QString fromView(std::string_view text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

// "warningBlankingMs" as "Warning blanking (ms)", "trough.kickCoil" as "Trough: kick coil": the
// label of a game.yaml key no table names.
QString humanized(std::string_view path)
{
    QStringList parts;
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t dot = path.find('.', start);
        const std::string_view part = path.substr(start, dot == std::string_view::npos
                                                             ? std::string_view::npos
                                                             : dot - start);
        QString words;
        for (const char c : part) {
            if (std::isupper(static_cast<unsigned char>(c)) && !words.isEmpty()) {
                words += QLatin1Char(' ');
                words += QChar::fromLatin1(static_cast<char>(std::tolower(c)));
            } else {
                words += QChar::fromLatin1(c);
            }
        }
        if (words.endsWith(QLatin1String(" ms"))) {
            words = words.left(words.size() - 3) + QStringLiteral(" (ms)");
        }
        parts << words;
        if (dot == std::string_view::npos) {
            break;
        }
        start = dot + 1;
    }
    for (QString& part : parts) {
        part[0] = part[0].toUpper();
    }
    if (parts.size() > 1) {
        const QString last = parts.takeLast();
        return parts.join(QStringLiteral(": ")) + QStringLiteral(": ") + last.toLower();
    }
    return parts.value(0);
}

// What the field means, for its tooltip; the important ones only.
QString fieldHelp(ComponentKind kind, const std::string& key)
{
    static const std::map<std::string, const char*> help = {
        {"maxPulseTime",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The longest the board keeps the output on, in ms, whatever the host "
                           "says. 0: no limit, which a coil needs hold power or a hold winding "
                           "for.")},
        {"minPulseTime",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The shortest pulse in ms: an off arriving earlier waits. For a coil "
                           "fired by a fast-flip switch (a sling, a jet) it is the kick length.")},
        {"coolDownTime",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long the board keeps a coil or motor off after it was on, in "
                           "ms, whatever the game asks meanwhile: a request in that time waits "
                           "for its end. For a coil the game fires again and again. 0: none. "
                           "Never on a flipper winding.")},
        {"fastFlipSwitch",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The switch that fires this output on the board itself, without "
                           "waiting for the host: a flipper button, a sling or jet switch.")},
        {"stopSwitches",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Switches that cut this output the moment they close: a flipper's "
                           "end-of-stroke switch, the ends of a motor's travel.")},
        {"holdWinding",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "This output is the hold winding of a pair driven as two outputs, "
                           "wound to stay on: it needs no maximum pulse time.")},
        {"dualWinding",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A coil with its own hold winding and an end-of-stroke contact that "
                           "hands over to it.")},
        {"ignoreGameOn",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Works with no game running, as a gun search at boot or a ball kicked "
                           "out of a lock after the game needs. For every coil the ROM fires "
                           "itself; not for flippers, slings and jets. The coin door still cuts "
                           "it.")},
        {"romSpeed",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A motor whose speed the ROM varies by pulsing it: ppuc measures it "
                           "and the board runs the motor at that share of its power.")},
        {"ballSearch",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Pulsed by ppuc's ball search.")},
        {"debounceMode",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "fastFlip: for a flipper button, reported at its first edge.")},
        {"button",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A cabinet button: not counted as play when ppuc decides the machine "
                           "is idle.")},
        {"opto",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A light barrier rather than a contact, as the game's switch matrix "
                           "marks it. Shown as such on the playfield; not part of the game "
                           "folder.")},
        {"pollEvents",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Whether the host asks the board for its switches. Automatic: when a "
                           "switch is on it.")},
        {"slowSwitches",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Polled every eighth cycle: for a board without latency-critical "
                           "switches, so the ones driving flippers answer sooner.")},
        {"firstInChain",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Answers first among the boards polled every cycle, for a switch the "
                           "ROM answers with a coil.")},
        {"virtual",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Declared, not built: the host owns its switches (the tilt inhibit).")},
        {"mount",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Where the board is built in. A playfield board is placed on the "
                           "playfield seen from below. Only the project's: not part of the game "
                           "folder.")},
        {"busPosition",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The board's place on the RS485 cable, 1 the first after the bus "
                           "master. It is the cable's order, not the board's number (its "
                           "address). The last board terminates the bus. Only the project's.")},
        {"rs485.master",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "What starts the RS485 bus: the PPUC/CPU, which terminates and biases "
                           "it, or a USB-RS485 adapter. Only the project's.")},
        {"rs485.adapterResistors",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Which of the resistors a USB-RS485 adapter has: none, the 120 Ohm "
                           "termination, or the bias. The boards make up for the others.")},
        {"rs485.masterMount",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Where the bus master is: under the playfield, in the cabinet's bottom, "
                           "in the backbox, or outside the machine (a USB-RS485 adapter at a PC). "
                           "Place it on the Playfield page, Boards, from below; the bus is drawn "
                           "from there. Only the project's.")},
        {"cabinetSize.width",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The cabinet's bottom inside, its width in millimetres, for the boards "
                           "there. Not set: some 560 mm.")},
        {"cabinetSize.length",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The cabinet's bottom inside, its length from the coin door to the "
                           "back in millimetres. Not set: some 1310 mm.")},
        {"backboxSize.width",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The backbox's back wall, its width in millimetres, for the boards "
                           "there. Not set: some 710 mm.")},
        {"backboxSize.height",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The backbox's back wall, its height in millimetres. Not set: some "
                           "710 mm.")},
        {"playfieldSize.width",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The playfield's width in millimetres, for the boards' size on it. "
                           "Not set: a WPC playfield's, 514 mm (20.25 inches).")},
        {"playfieldSize.length",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The playfield's length in millimetres. Not set: a WPC playfield's, "
                           "1067 mm (42 inches).")},
        {"role",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "effect: runs beside the game, the ROM's or a custom game's (LED "
                           "shows, PUP triggers, the interceptor). game: a custom game's own "
                           "rule, which runs only where the script engine does.")},
        {"variants",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The variants it is in; none checked: all of them.")},
        {"enabled",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Off: kept in the project and left out of the game folder, with "
                           "everything that belongs to it.")},
        {"ledRole",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Which list of its string the LED is in. A segment LED is described "
                           "by a segment of the string and not written on its own.")},
        {"segment",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The number of the string's segment the effect runs on; 0 on a "
                           "string without segments.")},
        {"segments",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Parts of the string an effect can run on alone: a number, then the "
                           "first and last LED position, as 1: 0-9, 2: 10-19.")},
        {"simpleTrigger.source",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The board starts the effect itself, without the host, when this "
                           "switch or lamp goes to the value. Needs the number and the value "
                           "too; none of the three for an effect only rules start.")},
        {"name",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The name rules start the effect by: ppuc.effectTrigger(name, value).")},
        {"fadeRate",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "0 to 7: how slowly LEDs fade, for effects that fade.")},
        {"size",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "0 to 3: the size of what moves, for effects that move.")},
        {"ioBoards.boardFlippers",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The boards drive the flippers themselves from game start to game "
                           "over. Each flipper's button, end-of-stroke switch and windings must "
                           "be on one board.")},
        {"description",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The name the tree, the tables and wiring.md show.")},
        {"title",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The name the tree shows.")},
        {"board",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The I/O board it is wired to.")},
        {"debounce",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long the switch must hold its new state before it counts, in ms (0 to "
                           "255): 1-3 for microswitches and optos, more for leaf switches, 20-50 for tilt "
                           "and slam tilt.")},
        {"power",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The output's power while on, 0 to 100 %. A 25 V device on a board powered with "
                           "48 V must not go above 50 %.")},
        {"holdPower",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The reduced power the output drops to after the time below, to hold a flipper "
                           "up or a magnet on; 0: none.")},
        {"holdPowerActivationTime",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long the output runs at full power before it drops to the hold power, in "
                           "ms.")},
        {"ledType",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The order of the colors the LEDs of the string take, as their datasheet gives "
                           "it (WS2812B: GRB).")},
        {"brightness",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The brightness of the whole string, 0 to 100 %.")},
        {"amount",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How many LEDs the string has.")},
        {"lightUp",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long an LED takes to light up, in ms, to look like a bulb.")},
        {"afterGlow",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long an LED takes to go dark, in ms, to look like a bulb.")},
        {"ledNumber",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The LED's position in its string, counting from 1 (io-boards.yaml counts from "
                           "0).")},
        {"color",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The LED's color when the game turns it on and no effect runs.")},
        {"red",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "For an RGB insert the ROM drives with three lamps (Stern SAM): the "
                           "lamp that lights the red. Green and blue get a lamp of their own, and "
                           "the number and the color do not apply. Needs board firmware 0.5.16. "
                           "Empty: one lamp.")},
        {"green",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "The lamp that lights the green.")},
        {"blue",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "The lamp that lights the blue.")},
        {"mixColors",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "For an insert that also shows orange, pink or turquoise: the levels "
                           "the ROM gives its three lamps make the color, not only their on and "
                           "off. Each change of color costs a little time on the bus. Needs "
                           "firmware 0.5.11 on every board.")},
        {"colors",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The effect's colors, up to three; most effects use the first.")},
        {"ledKind",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "What the LED physically is, for the tables and the playfield; not written to "
                           "the game folder.")},
        {"variantNumber",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The LED's lamp number in the variants named below, in place of its number: a "
                           "custom game's own lamp where the ROM drives two by one number. Take one the "
                           "ROM never drives (above 88 on WPC).")},
        {"numberVariants",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The variants in which the LED has its variant number; the others keep its "
                           "number.")},
        {"rows",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How many rows of the matrix are in use.")},
        {"columns",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Where the machine's first lamp column is on the Out_8x10. In the "
                           "board's socket for a Stern SAM's or a WPC's connector it is on Hi_8. "
                           "Empty: as the platform's connector.")},
        {"strobeTime",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "IO_16_8_1: how many microseconds each column is strobed, 20 to 5000. "
                           "Empty: 250 (firmware 0.5.13). Longer for long or slow wiring; a scan "
                           "of four columns takes five strobes.")},
        {"readDelay",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "IO_16_8_1: how many microseconds into a column's strobe the rows are "
                           "read, at most three quarters of it. Empty: 100. Longer when the rows "
                           "need longer to settle.")},
        {"on",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Whether the DIP switch is on.")},
        {"variant",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The variant (the ROM) this DIP switch belongs to.")},
        {"weight",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The order: lower runs or shows first.")},
        {"editorMode",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Whether the rule is written in Lua or was made with config-tool's Blockly.")},
        {"effect",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The effect the board runs.")},
        {"duration",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long the effect runs, in ms; 0: as long as it is triggered.")},
        {"frequency",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The frequency of the effect, in Hz.")},
        {"minIntensity",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The lowest power the effect goes down to, 0 to 100 %.")},
        {"maxIntensity",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The highest power the effect goes up to, 0 to 100 %.")},
        {"mode",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The game mode the effect runs in; 0: any.")},
        {"priority",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "An effect of a higher priority ends one of a lower priority that runs on the "
                           "same output or string.")},
        {"repeat",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How often the effect repeats; -1: until another of higher priority ends it.")},
        {"speed",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The effect's speed, in ms for one cycle: lower is faster.")},
        {"reverse",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "1 runs the effect the other way along the string.")},
        {"gamma",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Corrects the colors for the eye (gamma), so that dim colors look right.")},
        {"simpleTrigger.number",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The switch or lamp number whose change starts the effect on the board itself.")},
        {"simpleTrigger.value",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "On: when the switch closes or the lamp goes on. Off: when it opens or goes "
                           "off.")},
        {"durationMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long the slide stays on the screen, in ms; empty: as ppuc.ini says.")},
        {"text",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A line or two under the picture. Keep it short: it is read from across a room.")},
        {"ioBoards.platform",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The machine's platform, as PinMAME knows it (WPC, SYS11, ...). It decides the "
                           "numbering of switches, coils and lamps.")},
        {"ioBoards.coinDoorClosedSwitch",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The switch that tells the coin door is closed; 0: none.")},
        {"ioBoards.gameOnSolenoid",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The solenoid PinMAME turns on while a game runs; the boards fire coils only "
                           "while it is on. Choosing the platform sets it.")},
        {"ioBoards.serialPort",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The serial port of the RS485 adapter; ppuc-pinmame --serial overrides it for one run.")},
        {"ini.Game.Engine",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "pinmame runs the original ROM. script runs a custom game in Lua with ppuc's "
                           "game core, without a ROM.")},
        {"ini.Game.Rom",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The ROM's name, as PinMAME knows it (dh_lx2); its zip is "
                           "pinmame/roms/<name>.zip.")},
        {"ini.Game.AltSoundHardware",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The sound board of the ROM for AltSound packs that do not say it (wpcs, dcs, "
                           "...).")},
        {"gameYaml.kit",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Loads PPUC's game kit (lua/kit) before the rules: a ready-made scoring, mode "
                           "and lamp toolkit for custom games.")},

        {"gameYaml.tilt.switches",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The plumb bob and other tilt switches.")},
        {"gameYaml.tilt.slamSwitches",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The slam tilt switches, which end the game.")},
        {"gameYaml.tilt.warnings",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Warnings before the machine tilts: 2 means the third hit tilts. Works under "
                           "both engines.")},
        {"gameYaml.tilt.debounceMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "One shove swings the bob through the ring several times; within this many ms "
                           "that is one warning.")},
        {"gameYaml.tilt.warningBlankingMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "After a warning, the tilt switches are ignored this long, so that the swinging "
                           "bob does not use up the rest.")},
        {"gameYaml.tilt.warningLamp",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A lamp flashed on a warning; 0: none.")},
        {"gameYaml.tilt.warningLampMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long the warning lamp flashes, in ms.")},
        {"gameYaml.ballSave.enabled",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Gives a drained ball back within the time below. Works under both engines, "
                           "also on a ROM that never had a ball save.")},
        {"gameYaml.ballSave.seconds",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long the ball save lasts, in seconds.")},
        {"gameYaml.ballSave.startOn",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "When the time starts: when the ball leaves the shooter lane (best where there "
                           "is a lane switch), leaves the trough, or hits the first playfield switch.")},
        {"gameYaml.ballSave.drainSwitches",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The switches a drained ball passes: the outhole, the trough.")},
        {"gameYaml.ballSave.kickCoil",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The coil that serves the saved ball again.")},
        {"gameYaml.ballSave.kickPulseMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long that coil is pulsed, in ms; the board's own limits still apply.")},
        {"gameYaml.ballSave.shooterLaneSwitch",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The shooter lane switch, for starting the time when the ball leaves the lane.")},
        {"gameYaml.ballSave.playfieldSwitches",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Switches that mean the ball is in play, for starting the time on the first "
                           "one.")},
        {"gameYaml.ballSave.lamp",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The lamp that shows the ball save (shoot again); 0: none.")},
        {"gameYaml.ballSave.maxSavesPerBall",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How often one ball can be saved; 0: as often as the time allows.")},
        {"gameYaml.ballSave.onlyOnBalls",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The balls of a game the save is given on (1, 2, ...); empty: every ball.")},
        {"gameYaml.emGame.enabled",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Runs the game core (players, balls, scoring, tilt, attract) for this custom "
                           "game.")},
        {"gameYaml.emGame.ballsPerGame",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How many balls a game has.")},
        {"gameYaml.emGame.ballCount",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How many balls are in the machine; tilt clears when this many are back in the "
                           "trough.")},
        {"gameYaml.emGame.maxPlayers",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How many players a game can have.")},
        {"gameYaml.emGame.addPlayerThroughBall",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A player can still join while the first player is on this ball or before; 1 is "
                           "the classic rule.")},
        {"gameYaml.emGame.freePlay",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "No credits needed: start always starts a game.")},
        {"gameYaml.emGame.creditsPerCoin",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Credits a coin gives.")},
        {"gameYaml.emGame.maxCredits",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The most credits the machine keeps.")},
        {"gameYaml.emGame.startSwitch",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The start button.")},
        {"gameYaml.emGame.coinSwitches",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The coin switches.")},
        {"gameYaml.emGame.serviceCreditSwitch",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A service button that adds a credit.")},
        {"gameYaml.emGame.gameOnCoil",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The game-on relay, on while a game runs: it lets the boards fire the flippers "
                           "and coils.")},
        {"gameYaml.emGame.knockerCoil",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The knocker, fired for a replay.")},
        {"gameYaml.emGame.knockerPulseMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long the knocker is pulsed, in ms.")},
        {"gameYaml.emGame.gameOverLamp",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The game over lamp; 0: none.")},
        {"gameYaml.emGame.tiltLamp",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The tilt lamp; 0: none.")},
        {"gameYaml.emGame.ballInPlayLamp",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The ball in play lamp; 0: none.")},
        {"gameYaml.emGame.shootAgainLamp",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The shoot again lamp; 0: none.")},
        {"gameYaml.emGame.matchLamp",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The match lamp; 0: none.")},
        {"gameYaml.emGame.playerUpLamps",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The player up lamps, player 1 first.")},
        {"gameYaml.emGame.giStrings",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The GI strings the game turns on while it runs.")},
        {"gameYaml.emGame.giOnLevel",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The GI brightness while the game runs, 0 to 8.")},
        {"gameYaml.emGame.scoreDigits",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The score rolls over at this many digits, as an electro-mechanical reel does.")},
        {"gameYaml.emGame.bonusTimeoutMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A bonus rule that never finishes must not hang the machine: the ball goes on "
                           "after this many ms.")},
        {"gameYaml.emGame.gameOverHoldMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long the last scores stay after a game, in ms.")},
        {"gameYaml.emGame.attractPageMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long each attract page shows, in ms.")},
        {"gameYaml.emGame.trough.switches",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The trough's switches, one per ball place.")},
        {"gameYaml.emGame.trough.kickCoil",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The coil that serves a ball from the trough.")},
        {"gameYaml.emGame.trough.kickPulseMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long the trough coil is pulsed, in ms; the board's own limits still apply.")},
        {"gameYaml.emGame.trough.settleMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long the trough count must hold before it is believed, in ms: a shorter "
                           "closure does not end the ball.")},
        {"gameYaml.emGame.trough.kickRetryMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long to wait for a served ball to leave before serving again, in ms.")},
        {"gameYaml.emGame.trough.kickRetries",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How often a serve is tried again.")},
        {"gameYaml.emGame.shooterLane.switch",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The shooter lane switch.")},
        {"gameYaml.emGame.shooterLane.serveSettleMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long a served ball needs to settle in the lane, in ms.")},
        {"gameYaml.emGame.shooterLane.launchTimeoutMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long a ball may wait in the lane before the game takes it as launched, in "
                           "ms.")},
        {"gameYaml.emGame.tilt.inhibitSwitch",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A switch of the host's (on a virtual board) that keeps the flippers off while "
                           "tilted.")},
        {"gameYaml.emGame.tilt.inhibitBetweenBalls",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Keeps the flippers off between balls too.")},
        {"gameYaml.emGame.tilt.giOff",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Turns the GI off while tilted.")},
        {"gameYaml.emGame.tilt.endsBallOnly",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A tilt ends the ball; off: the player stays tilted for the rest of the game.")},
        {"gameYaml.emGame.tilt.slamEndsGame",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A slam tilt ends the game.")},
        {"gameYaml.emGame.tilt.skipBonus",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A tilted ball gets no bonus, as usual.")},
        {"gameYaml.emGame.tilt.extraBallSurvivesTilt",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "An extra ball is not lost by a tilt.")},
        {"gameYaml.emGame.tilt.recoverTimeoutMs",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "How long to wait for the balls to come back after a tilt, in ms.")},
        {"gameYaml.emGame.replay.thresholds",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The scores that award a replay, each once per game.")},
        {"gameYaml.emGame.replay.awardCredit",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A replay gives a credit.")},
        {"gameYaml.emGame.replay.awardExtraBall",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A replay gives an extra ball.")},
        {"gameYaml.emGame.match.enabled",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "Plays the match at the end of a game.")},
        {"gameYaml.emGame.match.awardCredit",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A match gives a credit.")},
    };
    // What depends on the kind (a switch's number is not a coil's).
    static const std::map<std::string, const char*> byKind = {
        {"switch.number",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The switch's number as PinMAME and the VPX scripts have it. Negative "
                           "numbers are cabinet switches beside the matrix (a SAM's -3 to 0); the game "
                           "folder, the rules and the logs have them as 240 (0), 241 (-1) to 255 (-15). "
                           "200 to 239: switches of your own the ROM never sees.")},
        {"switch.port",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The board's connector the switch is wired to.")},
        {"switch.button",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A cabinet or player switch: flipper, start, coin and service buttons. ppuc "
                           "leaves them out of the ball search and idle detection, and the start menu uses "
                           "the flipper and start buttons.")},
        {"matrixSwitch.button",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "A cabinet or player switch: flipper, start, coin and service buttons. ppuc "
                           "leaves them out of the ball search and idle detection, and the start menu uses "
                           "the flipper and start buttons.")},
        {"matrixSwitch.number",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The switch's number as PinMAME and the VPX scripts have it. 200 to 239: "
                           "switches of your own the ROM never sees.")},
        {"matrixSwitch.port",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The position in the matrix, from 0: column x rows + row.")},
        {"matrixLamp.number",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The lamp's number, as the game uses it.")},
        {"matrixLamp.port",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The position in the matrix, from 0: column x rows + row, the columns "
                           "being the supply side (Hi). It follows the number on the platforms "
                           "whose matrix is known, unless you set another.")},
        {"output.number",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The coil's number in the manual's solenoid table. WPC Fliptronic lower "
                           "flippers are 45 to 48 (power and hold, right then left). Above 100: a coil of "
                           "your own.")},
        {"output.port",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The board's connector the output is wired to.")},
        {"output.type",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "What the output drives: a coil, a flasher, a lamp, a motor or a shaker.")},
        {"led.number",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The lamp's number in the lamp matrix (a lamp), the solenoid's (a flasher) or "
                           "the GI string's (GI), as the manual gives it. Above 100: a lamp of your own.")},
        {"ledString.port",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The board's LED connector the string is wired to. The PPUC/CPU has four, "
                           "1 to 4.")},
        {"ledString.board",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The I/O board the string is wired to, or the PPUC/CPU, where that is the "
                           "RS485 bus master (Wiring page). On the PPUC/CPU it plays effects, but no "
                           "single lamps, flashers or GI.")},
        {"board.number",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The board's address, 0 to 15, as set on the board.")},
        {"board.type",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The kind of board: what its connectors can carry and which matrix it can run.")},
        {"dipSwitch.number",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The DIP switch's number, as the ROM counts them.")},
        {"rule.title",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The rule's name; with its order it gives the file name in rules/.")},
        {"slide.title",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The slide's heading.")},
        {"variant.title",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The variant's name, for the tree and the start menu; empty: what it is (the "
                           "ROM, or Custom Game).")},
        {"board.number",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The board's address on the bus, 0 to 7, set on the board's DIP "
                           "switch marked ADDRESS: in binary, switch 1 the lowest bit, ON a 1. "
                           "Beside it, the switch as it must be set.")},
        {"pwmEffect.name",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The name rules trigger the effect by (ppuc.effectTrigger).")},
        {"ledEffect.name",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The name rules trigger the effect by (ppuc.effectTrigger).")},
        {"ledEffect.segment",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                           "The number of the string's segment the effect runs on; 0 on a string without "
                           "segments.")},
    };
    if (const auto it = byKind.find(std::string(model::kindName(kind)) + "." + key);
        it != byKind.end()) {
        return ComponentEditor::tr(it->second);
    }
    const auto it = help.find(key);
    return it == help.end() ? QString() : ComponentEditor::tr(it->second);
}

// What the machine's platform fixes about the field, below its help.
QString platformHelp(const model::Game& game, ComponentKind kind, const std::string& key)
{
    const Value* name = model::fieldAt(game.game().fields, "ioBoards.platform");
    const model::Platform* platform =
        model::platformOf(name && name->isScalar() ? name->text() : std::string());
    if (!platform) {
        return {};
    }
    const QString machines = fromView(platform->machines);
    if (key == "ioBoards.gameOnSolenoid") {
        QStringList solenoids;
        for (const int number : platform->gameOnSolenoids) {
            solenoids << QString::number(number);
        }
        return ComponentEditor::tr("%1: %2").arg(machines, solenoids.join(QStringLiteral(", ")));
    }
    if (key == "ioBoards.coinDoorClosedSwitch") {
        return platform->coinDoorClosedSwitch != 0
                   ? ComponentEditor::tr("%1: %2").arg(machines).arg(platform->coinDoorClosedSwitch)
                   : ComponentEditor::tr("%1: the ROM reads none. A door switch wired to a board "
                                         "gets a number of your own, 200 to 239.")
                         .arg(machines);
    }
    if (key != "number" ||
        (kind != ComponentKind::Switch && kind != ComponentKind::MatrixSwitch)) {
        return {};
    }
    QStringList lines;
    lines << ComponentEditor::tr("%1, switch matrix: %2").arg(machines, fromView(platform->matrixRule));
    QStringList cabinet;
    for (const model::CabinetSwitch& known : platform->cabinet) {
        cabinet << QStringLiteral("%1 %2").arg(known.number).arg(fromView(known.name));
    }
    lines << ComponentEditor::tr("Cabinet: %1").arg(cabinet.join(QStringLiteral(", ")));
    if (!platform->flipperButtons.empty()) {
        QStringList buttons;
        for (const int number : platform->flipperButtons) {
            buttons << QString::number(number);
        }
        lines << ComponentEditor::tr("Flipper buttons, lower right, lower left, upper right, upper "
                                     "left: %1")
                     .arg(buttons.join(QStringLiteral(", ")));
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace

struct FieldContext {
    const FieldSpec& spec;
    const Component& component;
    const Value* value;
};

ComponentEditor::ComponentEditor(QWidget* parent)
    : QWidget(parent)
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    outer->addWidget(scroll);
    m_content = new QWidget(scroll);
    scroll->setWidget(m_content);
    m_layout = new QVBoxLayout(m_content);
}

bool ComponentEditor::focusField(const QString& key)
{
    // A field's widget, or a part of one ("cableColors.0", a table cell's key).
    QWidget* widget = fieldWidget(key);
    for (QString prefix = key; !widget && prefix.contains(QLatin1Char('.'));) {
        prefix.truncate(prefix.lastIndexOf(QLatin1Char('.')));
        widget = fieldWidget(prefix);
    }
    if (!widget) {
        return false;
    }
    if (auto* scroll = findChild<QScrollArea*>(); scroll && scroll->widget() == m_content) {
        scroll->ensureWidgetVisible(widget, 20, 40);
    }
    widget->setFocus(Qt::OtherFocusReason);
    return true;
}

void ComponentEditor::setEditHandler(std::function<void(edit::Command)> handler)
{
    m_handler = std::move(handler);
}

void ComponentEditor::show(const model::Game* game, const std::string& id,
                           const std::string& page)
{
    m_game = game;
    m_id = id;
    m_page = page;
    rebuild();
}

QString ComponentEditor::iniSectionTitle(std::string_view section)
{
    // ppuc.ini's section names where they say little to people; the others as they are.
    if (section == "Backbox") {
        return tr("Stream the display (Remote Backbox)");
    }
    if (section == "OutputFilters") {
        return tr("Rounded DMD corners");
    }
    if (section == "Attract") {
        return tr("Attract Mode Slideshow");
    }
    return fromView(section);
}

QString ComponentEditor::pageTitle(const std::string& page)
{
    if (page == "tilt") {
        return tr("Tilt");
    }
    if (page == "ballSave") {
        return tr("Ball Save");
    }
    if (page == "emGame") {
        return tr("Game Without ROM");
    }
    if (page == "switchGroups") {
        return tr("Switch Groups");
    }
    if (page == "coilGiMappings") {
        return tr("Coil-GI Mappings");
    }
    if (page == "display") {
        return tr("Displays");
    }
    if (page == "monitors") {
        return tr("Monitors");
    }
    // A display below Displays.
    if (page == "display:ZeDMD") {
        return tr("ZeDMD on USB");
    }
    if (page == "display:ZeDMD-WiFi") {
        return tr("ZeDMD over WiFi");
    }
    if (page == "display:ZeDMD-SPI") {
        return tr("ZeDMD on SPI");
    }
    if (page == "display:Pixelcade") {
        return tr("Pixelcade");
    }
    if (page == "display:PIN2DMD") {
        return tr("PIN2DMD");
    }
    if (page == "display:PinDMD3") {
        return tr("PinDMD3");
    }
    if (page == "display:VirtualDMD") {
        return tr("Virtual DMD");
    }
    if (page == "display:Translite") {
        return tr("Backbox Screen");
    }
    if (page == "sound") {
        return tr("Sound");
    }
    if (page == "attract") {
        return tr("Attract Mode");
    }
    if (page == "operation") {
        return tr("Operation");
    }
    if (page == "packs") {
        return tr("Packs and Rules");
    }
    if (page == "media") {
        return tr("Media");
    }
    if (page == "scoreboard") {
        return tr("Scoreboard");
    }
    if (page == "playfield") {
        return tr("Playfield");
    }
    if (page == "wiring") {
        return tr("Wiring");
    }
    if (page == "menu") {
        return tr("Start Menu Card");
    }
    if (page == "machine") {
        return tr("Machine");
    }
    if (page == "overview") {
        return tr("Overview");
    }
    if (page == "library") {
        return tr("Library");
    }
    if (page == "sources") {
        return tr("Manual and Sources");
    }
    return tr("Game");
}

QString ComponentEditor::machinePageTitle(const std::string& page)
{
    return page == "media" ? tr("Shared Files") : pageTitle(page);
}

QWidget* ComponentEditor::fieldWidget(const QString& key) const
{
    return m_content->findChild<QWidget*>(key);
}

void ComponentEditor::emitEdit(edit::Command command)
{
    if (!m_filling && m_handler && !command.isEmpty()) {
        m_handler(std::move(command));
        refreshAddressSwitch();
    }
}

void ComponentEditor::refreshAddressSwitch()
{
    const Component* board = m_game && (m_address || m_boardPicture) ? m_game->find(m_id) : nullptr;
    if (!board || board->kind != ComponentKind::Board) {
        return;
    }
    const Value* isVirtual = board->fields.find("virtual");
    const bool virtualBoard = isVirtual && isVirtual->toBool().value_or(false);
    if (m_address) {
        m_address->setBoard(model::textField(board->fields, "type"),
                            model::intField(board->fields, "number"), virtualBoard);
    }
    if (m_boardPicture) {
        m_boardPicture->setBoard(model::textField(board->fields, "type"), virtualBoard);
    }
    if (m_boardHardware) {
        m_boardHardware->setText(boardHardwareText(*m_game, *board));
    }
}

QString ComponentEditor::boardHardwareText(const model::Game& game, const Component& board)
{
    QStringList lines;
    const Value* isVirtual = board.fields.find("virtual");
    if (isVirtual && isVirtual->toBool().value_or(false)) {
        return {};
    }
    if (const model::BoardHardware* hardware =
            model::boardHardware(model::textField(board.fields, "type"))) {
        lines << tr("Hardware: <a href=\"%1\">%2</a>, %3 × %4 mm")
                     .arg(fromView(hardware->url),
                          fromView(hardware->url).section(QLatin1Char('/'), -1),
                          QLocale().toString(hardware->widthMm, 'f', 1),
                          QLocale().toString(hardware->heightMm, 'f', 1));
    }
    for (const model::BusNote& note : model::busNotes(game)) {
        if (note.board == &board) {
            const QString text = translated(note.text).toHtmlEscaped();
            lines << (note.important ? QStringLiteral("<b>⚠ %1</b>").arg(text) : text);
        }
    }
    return lines.join(QStringLiteral("<br>"));
}

QString ComponentEditor::kindTitle(ComponentKind kind)
{
    switch (kind) {
    case ComponentKind::Game:
        return tr("Game");
    case ComponentKind::Board:
        return tr("Board");
    case ComponentKind::Switch:
        return tr("Switch");
    case ComponentKind::Output:
        return tr("Output");
    case ComponentKind::PwmEffect:
        return tr("Effect");
    case ComponentKind::LedString:
        return tr("LED String");
    case ComponentKind::Led:
        return tr("LED");
    case ComponentKind::LedEffect:
        return tr("LED Effect");
    case ComponentKind::SwitchMatrix:
        return tr("Switch Matrix");
    case ComponentKind::MatrixSwitch:
        return tr("Matrix Switch");
    case ComponentKind::LampMatrix:
        return tr("Lamp Matrix");
    case ComponentKind::MatrixLamp:
        return tr("Matrix Lamp");
    case ComponentKind::DipSwitch:
        return tr("DIP Switch");
    case ComponentKind::Rule:
        return tr("Rule");
    case ComponentKind::Slide:
        return tr("Slide");
    case ComponentKind::Variant:
        return tr("Variant");
    }
    return {};
}

QString ComponentEditor::componentLabel(const Component& component)
{
    const Value& fields = component.fields;
    if (component.kind == ComponentKind::Variant) {
        // Its title, else what it is: "Original ROM dh_lx2", "Custom Game".
        const std::string rom = runtime::variantRom(component);
        const QString what = runtime::variantEngine(component) == "script"
                                 ? tr("Custom Game")
                                 : rom.empty() ? tr("Original ROM")
                                               : tr("Original ROM %1").arg(fromUtf8(rom));
        const QString title = fromUtf8(model::textField(fields, "title"));
        QString label = title.isEmpty() ? what : tr("%1 (%2)").arg(title, what);
        if (!model::isEnabled(fields)) {
            label += QLatin1Char(' ') + tr("(disabled)");
        }
        return label;
    }
    QString number;
    if (component.kind == ComponentKind::Led && model::mixesLamps(fields)) {
        number = fromUtf8(model::lampText(fields));
    } else if (fields.find("number")) {
        number = QString::number(model::intField(fields, "number"));
    } else if (component.kind == ComponentKind::Rule || component.kind == ComponentKind::Slide) {
        number = QString::number(model::intField(fields, "weight"));
    }
    const bool titled =
        component.kind == ComponentKind::Rule || component.kind == ComponentKind::Slide;
    const QString name = fromUtf8(model::textField(fields, titled ? "title" : "description"));
    QString label = kindTitle(component.kind);
    if (!number.isEmpty()) {
        label += QLatin1Char(' ') + number;
    }
    if (!name.isEmpty()) {
        label += QLatin1Char(' ') + name;
    }
    if (!model::isEnabled(fields)) {
        label += QLatin1Char(' ') + tr("(disabled)");
    }
    return label;
}

QString ComponentEditor::fieldLabel(ComponentKind kind, const std::string& key)
{
    static const std::map<std::string, const char*> labels = {
        {"title", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Title")},
        {"variant", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Variant")},
        {"variants", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Variants")},
        {"role", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Kind")},
        {"description", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Name")},
        {"number", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Number")},
        {"board", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Board")},
        {"port", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Connector")},
        {"type", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Type")},
        {"debounce", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Debounce (ms)")},
        {"debounceMode", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Debounce mode")},
        {"button", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Cabinet button")},
        {"opto", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Opto")},
        {"power", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Power")},
        {"minPulseTime", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Minimum pulse (ms)")},
        {"maxPulseTime", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Maximum pulse (ms)")},
        {"holdPower", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Hold power")},
        {"holdPowerActivationTime", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Hold power after (ms)")},
        {"coolDownTime", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Cool-down (ms)")},
        {"fastFlipSwitch", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Fast-flip switch")},
        {"stopSwitches", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Stop switches")},
        {"ballSearch", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Ball search")},
        {"dualWinding", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Dual-wound coil")},
        {"holdWinding", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Hold winding")},
        {"ignoreGameOn", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Runs without game on")},
        {"romSpeed", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Speed set by the ROM")},
        {"pollEvents", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Polled for switches")},
        {"slowSwitches", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Slow switches")},
        {"firstInChain", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Polled as first in chain")},
        {"virtual", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Host-owned (not built)")},
        {"mount", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Built in")},
        {"busPosition", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Place on the RS485 bus")},
        {"rs485.master", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "RS485 bus master")},
        {"rs485.adapterResistors", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Resistors on the USB adapter")},
        {"rs485.masterMount", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Bus master built in")},
        {"cabinetSize.width", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Cabinet bottom width (mm)")},
        {"cabinetSize.length", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Cabinet bottom length (mm)")},
        {"backboxSize.width", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Backbox width (mm)")},
        {"backboxSize.height", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Backbox height (mm)")},
        {"playfieldSize.width", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Playfield width (mm)")},
        {"playfieldSize.length", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Playfield length (mm)")},
        {"ledType", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "LED type")},
        {"brightness", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Brightness")},
        {"amount", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Number of LEDs")},
        {"lightUp", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Light up (ms)")},
        {"afterGlow", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "After glow (ms)")},
        {"ledNumber", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Position in the string")},
        {"red", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Red from lamp")},
        {"green", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Green from lamp")},
        {"blue", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Blue from lamp")},
        {"mixColors", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Mixed colors")},
        {"variantNumber", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Variant number")},
        {"numberVariants",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Variant number in")},
        {"ledRole", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Role")},
        {"color", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Color")},
        {"text", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Text")},
        {"cableColors", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Cable colors")},
        {"colors", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Colors")},
        {"gamma", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Gamma correction")},
        {"fadeRate", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Fade rate")},
        {"size", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Size")},
        {"segment", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Segment")},
        {"segments", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Segments")},
        {"simpleTrigger.source", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Triggered by")},
        {"simpleTrigger.number", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Trigger number")},
        {"simpleTrigger.value", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Trigger when it goes to")},
        {"durationMs", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Shown for (ms)")},
        {"image", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Picture")},
        {"markers", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Markers")},
        {"ledKind", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "LED kind")},
        {"name", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Machine name")},
        {"effect", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Effect")},
        {"duration", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Duration (ms)")},
        {"frequency", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Frequency")},
        {"minIntensity", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Minimum intensity")},
        {"maxIntensity", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Maximum intensity")},
        {"mode", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Mode")},
        {"priority", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Priority")},
        {"repeat", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Repeat")},
        {"speed", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Speed")},
        {"segment", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Segment")},
        {"reverse", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Reverse")},
        {"activeLow", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Active low")},
        {"rows", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Rows")},
        {"columns", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Columns")},
        {"strobeTime", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Strobe time (µs)")},
        {"readDelay", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Read delay (µs)")},
        {"on", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "On")},
        {"weight", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Order")},
        {"editorMode", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Edited as")},
        {"enabled", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Enabled")},
        {"notes", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Description")},
        {"ioBoards.platform", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Platform")},
        {"ini.Game.Rom", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "ROM")},
        {"ini.Game.Engine", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Engine")},
        {"ioBoards.coinDoorClosedSwitch",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Coin door closed switch")},
        {"ioBoards.gameOnSolenoid", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Game-on solenoid")},
        {"ioBoards.boardFlippers",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Flippers driven by the boards")},
        {"ioBoards.serialPort", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Serial port")},
        {"ini.Game.AltSoundHardware",
         QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "AltSound hardware (without a ROM)")},
        {"gameYaml.kit", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Load PPUC's game kit")},

        {"gameYaml.tilt.switches", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Tilt switches")},
        {"gameYaml.ballSave.seconds", QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Duration (s)")},
    };
    // A matrix member's "port" is its position in the matrix.
    if (key == "port" &&
        (kind == ComponentKind::MatrixSwitch || kind == ComponentKind::MatrixLamp)) {
        return tr("Position");
    }
    const auto it = labels.find(key);
    if (it != labels.end()) {
        return tr(it->second);
    }
    // game.yaml's keys by their name under the block ("gameYaml.emGame.trough.kickCoil").
    constexpr std::string_view blocks = "gameYaml.";
    if (key.rfind(blocks, 0) == 0) {
        const std::string rest = key.substr(blocks.size());
        const std::size_t dot = rest.find('.');
        return humanized(dot == std::string::npos ? rest : rest.substr(dot + 1));
    }
    return fromUtf8(key);
}

std::string ComponentEditor::pageOfField(const Component& component, const std::string& field)
{
    if (component.kind != ComponentKind::Game && component.kind != ComponentKind::Variant) {
        return {};
    }
    std::string page;
    if (field.rfind("ini.", 0) == 0) {
        const std::string rest = field.substr(4);
        const std::size_t dot = rest.find('.');
        page = dot == std::string::npos
                   ? std::string()
                   : std::string(model::iniPage(rest.substr(0, dot), rest.substr(dot + 1)));
        // A DMD's Enabled is a variant's box on its Displays page.
        if (component.kind == ComponentKind::Variant && page.rfind("display:", 0) == 0) {
            page = "display";
        }
    } else if (field == "scoreboard") {
        page = "scoreboard";
    } else if (field.rfind("ioBoards.switchGroups", 0) == 0) {
        page = "switchGroups";
    } else if (field.rfind("ioBoards.coilGiMappings", 0) == 0) {
        page = "coilGiMappings";
    } else if (const model::FieldSpec* spec = model::fieldSpec(component.kind, field)) {
        page = std::string(spec->page);
    } else if (field.rfind("gameYaml.", 0) == 0) {
        // A key below a block's field: the block's page ("gameYaml.tilt.switches.0").
        const std::string rest = field.substr(9);
        page = rest.substr(0, rest.find('.'));
    }
    if (page.empty() && component.kind == ComponentKind::Game) {
        page = "machine";
    }
    return page;
}

void ComponentEditor::setIssues(const std::vector<validate::Issue>& issues)
{
    if (!m_issues) {
        return;
    }
    QStringList lines;
    std::map<std::string, QStringList> byField;
    // The machine's and a variant's issues on the page that has their field, not on every page.
    const Component* shown = m_game ? m_game->find(m_id) : nullptr;
    const bool paged = shown && (shown->kind == ComponentKind::Game ||
                                 shown->kind == ComponentKind::Variant);
    const std::string page = m_page.empty() && shown && shown->kind == ComponentKind::Game
                                 ? std::string("machine")
                                 : m_page;
    for (const validate::Issue& issue : issues) {
        if (issue.componentId != m_id) {
            continue;
        }
        if (paged && pageOfField(*shown, issue.field) != page) {
            continue;
        }
        const QString text = translated(issue.text, issue.message);
        lines << (issue.severity == validate::Severity::Error ? tr("Error: %1") : tr("Warning: %1"))
                     .arg(text);
        if (!issue.field.empty()) {
            byField[issue.field] << text;
        }
    }
    m_issues->setText(lines.join(QLatin1Char('\n')));
    // The overview counts them by step instead.
    m_issues->setVisible(!lines.isEmpty() && !m_overview);
    if (m_overview) {
        fillOverview(issues);
    }
    if (m_lua) {
        std::vector<validate::Issue> own;
        for (const validate::Issue& issue : issues) {
            if (issue.componentId == m_id) {
                own.push_back(issue);
            }
        }
        m_lua->setIssues(own);
    }
    // The fields an issue is about are marked, with the issue as their tooltip.
    for (QWidget* widget : m_content->findChildren<QWidget*>()) {
        const QVariant key = widget->property("fieldKey");
        if (!key.isValid()) {
            continue;
        }
        const auto it = byField.find(toUtf8(key.toString()));
        const bool marked = it != byField.end();
        widget->setStyleSheet(marked ? QStringLiteral("border: 1px solid #d03030;") : QString());
        const QString help = widget->property("fieldHelp").toString();
        widget->setToolTip(marked ? it->second.join(QLatin1Char('\n')) +
                                        (help.isEmpty() ? QString() : QStringLiteral("\n\n") + help)
                                  : help);
    }
}

namespace {

// Empties a layout, the widgets of its nested layouts too (a row of buttons): left behind, they
// would stay on the page where they were, over the next one.
void clearLayout(QLayout* layout)
{
    QLayoutItem* item = nullptr;
    while ((item = layout->takeAt(0)) != nullptr) {
        if (QWidget* widget = item->widget()) {
            // Hidden now, deleted later: it may be the widget whose signal led here.
            widget->hide();
            widget->deleteLater();
        } else if (QLayout* nested = item->layout()) {
            clearLayout(nested);
        }
        delete item;
    }
}

} // namespace

void ComponentEditor::rebuild()
{
    m_filling = true;
    // The blocks editor stays: its page is made once, and a web browser's stays connected.
    if (m_blocks) {
        m_blocks->hide();
        m_blocks->setParent(this);
    }
    // The old form goes as a whole: its widgets hold lambdas over the component they showed.
    clearLayout(m_layout);
    m_issues = nullptr;
    m_overview = nullptr;
    m_form = nullptr;
    m_address = nullptr;
    m_boardPicture = nullptr;
    m_boardHardware = nullptr;
    m_others = nullptr;
    m_lua = nullptr;
    m_fields = m_layout;
    m_code = m_layout;

    const Component* component = m_game ? m_game->find(m_id) : nullptr;
    if (m_blocks && !(component && blockly::isBlocklyRule(*component))) {
        m_blocks->clearRule();
    }
    if (!component) {
        auto* empty = new QLabel(tr("Choose a board, a device or a rule on the left."), m_content);
        empty->setAlignment(Qt::AlignCenter);
        m_layout->addWidget(empty);
        m_filling = false;
        return;
    }

    // The game and its variants have pages of settings (the tree's "Settings").
    const bool paged =
        component->kind == ComponentKind::Game || component->kind == ComponentKind::Variant;
    QString heading = component->kind == ComponentKind::Game ? fromUtf8(m_game->title())
                                                             : componentLabel(*component);
    // The machine's page has the game's own fields, as its entry at the top does.
    const std::string fieldPage = m_page == "machine" ? std::string() : m_page;
    if (paged && !fieldPage.empty()) {
        heading = (component->kind == ComponentKind::Game ? machinePageTitle(m_page)
                                                          : pageTitle(m_page)) +
                  QStringLiteral(" - ") + heading;
    }
    auto* title = new QLabel(QStringLiteral("<b>%1</b>").arg(heading.toHtmlEscaped()), m_content);
    m_layout->addWidget(title);
    m_issues = new QLabel(m_content);
    m_issues->setObjectName(QStringLiteral("pageIssues"));
    m_issues->setWordWrap(true);
    m_issues->setStyleSheet(QStringLiteral("color: #b02020;"));
    m_issues->hide();
    m_layout->addWidget(m_issues);
    // An LED effect plays above its fields, as io-boards will play it, and follows each edit.
    if (component->kind == ComponentKind::LedEffect) {
        auto* preview = new LedEffectPreview(m_content);
        const std::string id = m_id;
        preview->setSource([this, id] {
            return m_game ? ledEffectRun(*m_game, id) : std::optional<LedEffectRun>();
        });
        m_layout->addWidget(preview);
    }

    if (component->kind == ComponentKind::Rule) {
        m_fields = addRuleSidebar(*component);
    }
    auto* formWidget = new QWidget(m_content);
    m_form = new QFormLayout(formWidget);
    m_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_fields->addWidget(formWidget);
    // Expert fields (model/Tier.h) only with `Show all settings`, unless they have a value.
    const bool allSettings = showAllSettings();
    int expertFields = 0;
    int hidden = 0;
    for (const FieldSpec& spec : model::fieldsOf(component->kind)) {
        if (spec.custom) {
            continue;
        }
        if (paged && spec.page != fieldPage) {
            continue;
        }
        // A field that does not apply for another's value (FieldSpec::shownWhen), or is about the
        // lamps of a string on the PPUC/CPU, which has none.
        const bool lampsOnly = spec.key == "lightUp" || spec.key == "afterGlow";
        if (!model::fieldShown(spec, component->fields) ||
            (lampsOnly && model::isOnCpu(*m_game, *component))) {
            continue;
        }
        const Value* value = model::fieldAt(component->fields, spec.key);
        const bool set = value && !value->isEmpty() &&
                         !(value->isScalar() && value->text().empty());
        if (spec.tier == model::Tier::Expert && !set) {
            ++expertFields;
            if (!allSettings) {
                ++hidden;
                continue;
            }
        }
        addField({spec, *component, value});
    }
    if (expertFields > 0) {
        m_fields->insertWidget(m_fields->indexOf(formWidget), makeShowAllToggle(hidden));
    }
    if (paged) {
        if (m_page == "tilt" || m_page == "ballSave" || m_page == "emGame") {
            auto* note = new QLabel(
                tr("Fields not set are not written, and ppuc uses its own default for them."),
                m_content);
            note->setWordWrap(true);
            m_layout->insertWidget(2, note);
            if (m_page == "emGame") {
                addEmNames();
            }
        } else if (m_page == "switchGroups") {
            addSwitchGroups();
        } else if (m_page == "coilGiMappings") {
            addCoilGiMappings();
        } else if (m_page == "overview") {
            addOverview();
        } else if (m_page == "library") {
            addLibrary();
        } else if (m_page == "monitors") {
            addMonitors();
        } else if (m_page == "scoreboard") {
            auto* scoreboard = new ScoreboardPage(
                m_game, m_id, [this](edit::Command command) { emitEdit(std::move(command)); },
                m_content);
            const std::string id = m_id;
            connect(scoreboard, &ScoreboardPage::mediaRequested, this,
                    [this, id] { Q_EMIT openPageRequested(id, "media"); });
            m_layout->addWidget(scoreboard, 1);
        } else if (m_page == "sources") {
            m_layout->addWidget(
                new SourcesPage(
                    m_game, [this](edit::Command command) { emitEdit(std::move(command)); },
                    m_content),
                1);
        } else if (isIniPage(m_page)) {
            addIniSettings();
        } else if (m_page == "wiring") {
            addWiring();
        } else if (m_page == "playfield") {
            // The machine's, or a variant's with its own picture.
            auto* playfield = new PlayfieldPage(
                m_game, [this](edit::Command command) { emitEdit(std::move(command)); },
                m_content, component->kind == ComponentKind::Variant ? m_id : std::string());
            connect(playfield, &PlayfieldPage::openRequested, this,
                    &ComponentEditor::openRequested);
            m_layout->addWidget(playfield, 1);
        } else if (m_page == "media") {
            // The machine's files, or a variant's own.
            m_layout->addWidget(new MediaPage(
                                    m_game, [this](edit::Command command) { emitEdit(std::move(command)); },
                                    m_content,
                                    component->kind == ComponentKind::Variant ? m_id : std::string()),
                                1);
        }
    }
    addOtherFields();
    if (m_page == "machine" || (component->kind == ComponentKind::Variant && m_page.empty())) {
        addVpxTable(*component);
        addHandbooks(*component);
    }
    if (component->kind == ComponentKind::Variant && m_page.empty() &&
        runtime::variantEngine(*component) == "script") {
        addKitAddons(*component);
    }
    if (component->kind == ComponentKind::LampMatrix) {
        addLampPlaces(*component);
    }
    if (component->kind == ComponentKind::Rule) {
        addRuleEditor();
    } else if (component->kind == ComponentKind::Slide) {
        m_layout->addWidget(new SlideEditor(
                                m_game, m_id,
                                [this](edit::Command command) { emitEdit(std::move(command)); },
                                m_content),
                            1);
    } else if (m_page != "wiring" && m_page != "playfield" && m_page != "media" &&
               m_page != "library" && m_page != "sources" && m_page != "scoreboard") {
        // A page of fields keeps them at the top; a page that is one view (the wiring, the
        // playfield, the media, the library, the sources) gives it the whole height.
        m_layout->addStretch(1);
    }
    m_filling = false;
}

void ComponentEditor::addField(const FieldContext& context)
{
    const FieldSpec& spec = context.spec;
    const Component& component = context.component;
    const Value* value = context.value;
    const std::string key(spec.key);
    const std::string id = component.id;
    // A field others depend on builds the form again, with them shown or not.
    // The platform sets others (model::followPlatform()).
    const bool showsOthers = model::showsOtherFields(component.kind, key) ||
                             key == "ioBoards.platform";
    auto set = [this, id, key, showsOthers](std::optional<Value> newValue) {
        emitEdit(edit::setField(*m_game, id, key, std::move(newValue)));
        if (showsOthers) {
            QTimer::singleShot(0, this, [this] {
                if (!m_filling) {
                    // Whoever goes through the form with the keyboard stays where they are.
                    const QWidget* focused = QApplication::focusWidget();
                    const QString name = focused && m_content->isAncestorOf(focused)
                                             ? focused->objectName()
                                             : QString();
                    rebuild();
                    const QList<QWidget*> again =
                        name.isEmpty() ? QList<QWidget*>() : m_content->findChildren<QWidget*>(name);
                    if (!again.isEmpty()) {
                        again.back()->setFocus();
                    }
                }
            });
        }
    };
    if (key == "cableColors") {
        addCableColors(component, value);
        return;
    }

    QWidget* widget = createFieldWidget(*m_game, spec, component, value, m_content, set);

    widget->setObjectName(fromUtf8(key));
    widget->setProperty("fieldKey", fromUtf8(key));
    QString help = fieldHelp(component.kind, key);
    if (const QString numbers = platformHelp(*m_game, component.kind, key); !numbers.isEmpty()) {
        help += QStringLiteral("\n\n") + numbers;
    }
    widget->setProperty("fieldHelp", help);
    widget->setToolTip(help);
    // The label shows it too: that is where the mouse goes to read what a field is.
    auto* label = new QLabel(fieldLabel(component.kind, key), m_content);
    if (spec.tier == model::Tier::Important) {
        QFont bold = label->font();
        bold.setBold(true);
        label->setFont(bold);
    }
    label->setToolTip(help);
    label->setBuddy(widget);
    if (component.kind == ComponentKind::Board && key == "number") {
        // Beside the number, the address switch as it must be set for it; it follows the
        // number and the type as they are edited.
        auto* row = new QWidget(m_content);
        auto* layout = new QHBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(widget, 0, Qt::AlignTop);
        m_address = new AddressSwitchView(row);
        layout->addWidget(m_address, 1);
        m_form->addRow(label, row);
        refreshAddressSwitch();
        return;
    }
    if (component.kind == ComponentKind::Board && key == "type") {
        // Below the type, a photo of such a board; it follows the type as it is edited.
        auto* column = new QWidget(m_content);
        auto* layout = new QVBoxLayout(column);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(widget);
        m_boardPicture = new BoardPicture(column);
        layout->addWidget(m_boardPicture);
        // The board's PCB: its repository and size; and what to set on it for the bus.
        m_boardHardware = new QLabel(column);
        m_boardHardware->setObjectName(QStringLiteral("boardHardware"));
        m_boardHardware->setOpenExternalLinks(true);
        m_boardHardware->setTextInteractionFlags(Qt::TextBrowserInteraction);
        m_boardHardware->setWordWrap(true);
        layout->addWidget(m_boardHardware);
        m_form->addRow(label, column);
        refreshAddressSwitch();
        return;
    }
    m_form->addRow(label, widget);
}

void ComponentEditor::addCableColors(const Component& component, const Value* value)
{
    // The two wires of a device, each where it goes: as config-tool's cable color 1 and 2.
    struct Wire {
        const char* label;
        const char* help;
    };
    std::array<Wire, 2> wires = {
        Wire{QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Wire to the input"),
             QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                               "The wire from the switch to the board's input. Write it as the "
                               "manual does, base color first: Gry-Yel is a gray wire with a "
                               "yellow stripe.")},
        Wire{QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Wire to ground"),
             QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                               "The wire on the other side of the switch, to ground.")}};
    if (component.kind == ComponentKind::Output) {
        wires = {Wire{QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Wire to power (+)"),
                      QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                                        "The wire on the supply side, carrying the positive "
                                        "voltage; a coil's diode has its banded end here. "
                                        "Write it as the manual does, base color first.")},
                 Wire{QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                                        "Wire to ground (driver)"),
                      QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                                        "The wire on the driver side, which the board's output "
                                        "switches to ground; a WPC manual lists it as the DRIVE "
                                        "WIRE.")}};
    } else if (component.kind == ComponentKind::MatrixSwitch) {
        wires = {Wire{QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Wire to the row"),
                      QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                                        "The wire to the matrix row, the return the board reads.")},
                 Wire{QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Wire to the column"),
                      QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor",
                                        "The wire to the matrix column, the strobe the board "
                                        "drives.")}};
    }
    std::array<QString, 2> current;
    if (value && value->isList()) {
        for (std::size_t i = 0; i < 2 && i < value->items().size(); ++i) {
            current[i] = fromUtf8(value->items()[i].text());
        }
    }
    std::array<QLineEdit*, 2> edits{};
    for (std::size_t i = 0; i < 2; ++i) {
        auto* edit = new QLineEdit(current[i], m_content);
        edit->setObjectName(QStringLiteral("cableColors.%1").arg(i));
        edit->setProperty("fieldKey", QStringLiteral("cableColors"));
        edit->setProperty("fieldHelp", tr(wires[i].help));
        edit->setToolTip(tr(wires[i].help));
        edit->setPlaceholderText(tr("color, as Gry-Yel"));
        auto* label = new QLabel(tr(wires[i].label), m_content);
        label->setToolTip(tr(wires[i].help));
        label->setBuddy(edit);
        m_form->addRow(label, edit);
        edits[i] = edit;
    }
    const std::string id = component.id;
    for (QLineEdit* edit : edits) {
        connect(edit, &QLineEdit::textEdited, this, [this, id, edits] {
            const QString first = edits[0]->text().trimmed();
            const QString second = edits[1]->text().trimmed();
            std::optional<Value> list;
            if (!first.isEmpty() || !second.isEmpty()) {
                // Both places, so that the second stays the second when the first is empty.
                list = Value::list();
                list->push(Value::string(toUtf8(first)));
                list->push(Value::string(toUtf8(second)));
            }
            emitEdit(edit::setField(*m_game, id, "cableColors", std::move(list)));
        });
    }
}

void ComponentEditor::addOtherFields()
{
    const Component* component = m_game->find(m_id);
    // The fields no form field covers. The game's and a variant's are their whole files, too
    // much to list.
    if (component->kind == ComponentKind::Game || component->kind == ComponentKind::Variant) {
        return;
    }
    std::vector<const Value::Member*> others;
    for (const Value::Member& member : component->fields.members()) {
        if (!model::fieldSpec(component->kind, member.first) &&
            member.first != model::kindInfo(component->kind).parentKey) {
            others.push_back(&member);
        }
    }
    if (others.empty()) {
        return;
    }
    m_fields->addWidget(new QLabel(tr("Other fields"), m_content));
    m_others = new QTableWidget(static_cast<int>(others.size()), 2, m_content);
    m_others->setHorizontalHeaderLabels({tr("Field"), tr("Value")});
    m_others->horizontalHeader()->setStretchLastSection(true);
    m_others->verticalHeader()->hide();
    for (int row = 0; row < static_cast<int>(others.size()); ++row) {
        const Value::Member& member = *others[static_cast<std::size_t>(row)];
        auto* key = new QTableWidgetItem(fromUtf8(member.first));
        key->setFlags(key->flags() & ~Qt::ItemIsEditable);
        QString text;
        if (member.second.isScalar()) {
            text = fromUtf8(member.second.text());
        } else if (member.second.isList()) {
            text = tr("(%n item(s))", nullptr, static_cast<int>(member.second.items().size()));
        } else if (member.second.isMap()) {
            text = tr("(%n entries)", nullptr, static_cast<int>(member.second.members().size()));
        } else {
            text = tr("(written by the tool)");
        }
        auto* value = new QTableWidgetItem(text);
        value->setData(Qt::UserRole, fromUtf8(member.first));
        if (!member.second.isScalar()) {
            value->setFlags(value->flags() & ~Qt::ItemIsEditable);
        }
        m_others->setItem(row, 0, key);
        m_others->setItem(row, 1, value);
    }
    m_others->resizeColumnToContents(0);
    m_others->setMaximumHeight(28 + 24 * static_cast<int>(others.size()));
    const std::string id = m_id;
    connect(m_others, &QTableWidget::itemChanged, this, [this, id](QTableWidgetItem* item) {
        if (m_filling || item->column() != 1) {
            return;
        }
        const std::string key = toUtf8(item->data(Qt::UserRole).toString());
        const Component* component = m_game->find(id);
        const Value* field = component ? component->fields.find(key) : nullptr;
        if (!field || !field->isScalar()) {
            return;
        }
        // A number stays a number and a string a string; what the field was decides.
        const std::string text = toUtf8(item->text());
        emitEdit(edit::setField(*m_game, id, key,
                                field->isString() ? Value::string(text) : Value::plain(text)));
    });
    m_fields->addWidget(m_others);
}

QVBoxLayout* ComponentEditor::addRuleSidebar(const Component& rule)
{
    // While the sidebar is closed, the bar above the Lua sums the rule up:
    // "Order 530 · game rule · Trinity".
    QStringList summary = {tr("Order %1").arg(model::intField(rule.fields, "weight")),
                           runtime::ruleRole(rule) == runtime::kRuleGame ? tr("game rule")
                                                                         : tr("effect")};
    QStringList variants;
    if (const Value* ids = rule.fields.find("variants"); ids && ids->isList()) {
        for (const Value& id : ids->items()) {
            const Component* variant = m_game->find(id.text());
            variants << (variant ? fromUtf8(model::textField(variant->fields, "title"))
                                 : fromUtf8(id.text()));
        }
    }
    summary << (variants.isEmpty() ? tr("all variants") : variants.join(QStringLiteral(", ")));
    if (!model::isEnabled(rule.fields)) {
        summary << tr("disabled");
    }

    auto* bar = new QHBoxLayout;
    auto* summaryLabel = new QLabel(summary.join(QStringLiteral(" · ")), m_content);
    summaryLabel->setObjectName(QStringLiteral("ruleSummary"));
    summaryLabel->setEnabled(false);
    bar->addWidget(summaryLabel, 1);
    auto* toggle = new QToolButton(m_content);
    toggle->setObjectName(QStringLiteral("ruleDetails"));
    toggle->setCheckable(true);
    toggle->setAutoRaise(true);
    toggle->setText(tr("Details"));
    toggle->setToolTip(tr("Shows or hides the rule's title, order, kind, variants and "
                          "description beside the Lua"));
    // At the right edge, above the details it shows, also while the summary is hidden.
    bar->addWidget(toggle, 0, Qt::AlignRight);
    m_layout->addLayout(bar);

    auto* splitter = new QSplitter(Qt::Horizontal, m_content);
    splitter->setObjectName(QStringLiteral("ruleSplitter"));
    splitter->setChildrenCollapsible(false);
    auto* code = new QWidget(splitter);
    m_code = new QVBoxLayout(code);
    m_code->setContentsMargins(0, 0, 0, 0);

    auto* sidebar = new QScrollArea(splitter);
    sidebar->setObjectName(QStringLiteral("ruleDetailsBox"));
    sidebar->setWidgetResizable(true);
    sidebar->setFrameShape(QFrame::NoFrame);
    sidebar->setMinimumWidth(240);
    // The fields fit the sidebar's width, however narrow: never a part out of sight.
    sidebar->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    code->setMinimumWidth(320);
    auto* fields = new QWidget(sidebar);
    auto* layout = new QVBoxLayout(fields);
    layout->setContentsMargins(6, 0, 0, 0);
    sidebar->setWidget(fields);
    splitter->addWidget(code);
    splitter->addWidget(sidebar);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    m_layout->addWidget(splitter, 1);

    QSettings settings;
    const bool open = settings.value(QStringLiteral("editor/ruleSidebar"), true).toBool();
    const QByteArray sizes = settings.value(QStringLiteral("editor/ruleSidebarSizes")).toByteArray();
    if (!sizes.isEmpty()) {
        splitter->restoreState(sizes);
    } else {
        splitter->setSizes({560, 380});
    }
    sidebar->setVisible(open);
    summaryLabel->setVisible(!open);
    toggle->setChecked(open);
    toggle->setArrowType(open ? Qt::RightArrow : Qt::LeftArrow);
    toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    connect(toggle, &QToolButton::toggled, this, [sidebar, summaryLabel, toggle](bool shown) {
        sidebar->setVisible(shown);
        summaryLabel->setVisible(!shown);
        toggle->setArrowType(shown ? Qt::RightArrow : Qt::LeftArrow);
        QSettings().setValue(QStringLiteral("editor/ruleSidebar"), shown);
    });
    connect(splitter, &QSplitter::splitterMoved, this, [splitter] {
        QSettings().setValue(QStringLiteral("editor/ruleSidebarSizes"), splitter->saveState());
    });
    return layout;
}

void ComponentEditor::addRuleEditor()
{
    const Component* rule = m_game->find(m_id);
    const std::string id = m_id;
    const bool built = blockly::isBlocklyRule(*rule);
    if (built) {
        // Built with blocks: its Lua is what the blocks make, unless it was changed since; then
        // it is made again from the blocks, or the rule becomes a Lua rule.
        blockly::RuleBlocks state;
        for (blockly::RuleBlocks& each : blockly::checkRules(*m_game)) {
            if (each.ruleId == id) {
                state = std::move(each);
            }
        }
        auto* box = new QWidget(m_content);
        box->setObjectName(QStringLiteral("blocklyState"));
        auto* row = new QHBoxLayout(box);
        row->setContentsMargins(0, 0, 0, 0);
        auto* note = new QLabel(box);
        note->setObjectName(QStringLiteral("blocklyNote"));
        note->setWordWrap(true);
        if (!state.error.empty()) {
            note->setText(tr("This rule is built with blocks, but they make no Lua: %1")
                              .arg(fromUtf8(state.error)));
        } else if (state.same) {
            note->setText(tr("This rule is built with blocks: its Lua is made from them at every "
                             "change. To write the Lua by hand, make it a Lua rule."));
        } else {
            note->setText(tr("This rule is built with blocks, but its Lua is not what they make: "
                             "it was changed by hand or by a script. Make the Lua from the blocks "
                             "again (the changes go; so they do at the next change of the "
                             "blocks), or make it a Lua rule (the blocks are no longer used)."));
            note->setStyleSheet(QStringLiteral("color: #b06000"));
        }
        row->addWidget(note, 1);
        if (state.error.empty() && !state.same) {
            auto* fromBlocks = new QPushButton(tr("Lua From the Blocks"), box);
            fromBlocks->setObjectName(QStringLiteral("luaFromBlocks"));
            const std::string lua = state.generated;
            connect(fromBlocks, &QPushButton::clicked, this, [this, id, lua] {
                emitEdit(edit::setAttachment(*m_game, id, "lua", lua));
            });
            row->addWidget(fromBlocks);
        }
        auto* toLua = new QPushButton(tr("Make It a Lua Rule"), box);
        toLua->setObjectName(QStringLiteral("makeLuaRule"));
        toLua->setToolTip(tr("From now on the rule is its Lua; its blocks stay in the project "
                             "but make nothing."));
        connect(toLua, &QPushButton::clicked, this, [this, id] {
            emitEdit(edit::setField(*m_game, id, "editorMode", Value::string("lua")));
        });
        row->addWidget(toLua);
        m_code->addWidget(box);
    } else if (rule->attachments.count("blockly.json") > 0) {
        // A Lua rule that was built with blocks, which stay in the project: back to them.
        auto* box = new QWidget(m_content);
        box->setObjectName(QStringLiteral("blocklyState"));
        auto* row = new QHBoxLayout(box);
        row->setContentsMargins(0, 0, 0, 0);
        auto* note = new QLabel(tr("This rule was built with blocks; its Lua is written by hand "
                                   "now."),
                                box);
        note->setObjectName(QStringLiteral("blocklyNote"));
        note->setWordWrap(true);
        row->addWidget(note, 1);
        auto* toBlocks = new QPushButton(tr("Back to the Blocks"), box);
        toBlocks->setObjectName(QStringLiteral("useBlocks"));
        toBlocks->setToolTip(tr("The blocks are edited again, and the Lua is made from them at "
                                "their next change: what was written by hand then goes."));
        connect(toBlocks, &QPushButton::clicked, this,
                [this, id] { emitEdit(edit::useBlocks(*m_game, id)); });
        row->addWidget(toBlocks);
        m_code->addWidget(box);
    } else if (const auto lua = rule->attachments.find("lua");
               lua == rule->attachments.end() ||
               QString::fromStdString(lua->second).trimmed().isEmpty()) {
        // A new rule, its Lua still empty: it can be built with blocks instead.
        auto* box = new QWidget(m_content);
        box->setObjectName(QStringLiteral("blocklyState"));
        auto* row = new QHBoxLayout(box);
        row->setContentsMargins(0, 0, 0, 0);
        auto* note = new QLabel(tr("Write the rule's Lua below, or build the rule with blocks."),
                                box);
        note->setObjectName(QStringLiteral("blocklyNote"));
        note->setWordWrap(true);
        row->addWidget(note, 1);
        auto* toBlocks = new QPushButton(tr("Build With Blocks"), box);
        toBlocks->setObjectName(QStringLiteral("useBlocks"));
        toBlocks->setToolTip(tr("The rule is built with blocks, as in config-tool; its Lua is "
                                "made from them."));
        connect(toBlocks, &QPushButton::clicked, this,
                [this, id] { emitEdit(edit::useBlocks(*m_game, id)); });
        row->addWidget(toBlocks);
        m_code->addWidget(box);
    }
    m_lua = new LuaEditor(m_content);
    m_lua->setGame(*m_game);
    const auto lua = rule->attachments.find("lua");
    m_lua->setText(lua == rule->attachments.end() ? QString() : fromUtf8(lua->second));
    connect(m_lua, &LuaEditor::textEdited, this, [this, id](const QString& text) {
        if (!m_filling) {
            emitEdit(edit::setAttachment(*m_game, id, "lua", toUtf8(text)));
        }
    });
    if (built) {
        // The blocks, and the Lua they make to read beside them.
        m_lua->setReadOnly(true);
        if (!m_blocks) {
            m_blocks = new BlocklyEditor(this);
            connect(m_blocks, &BlocklyEditor::blocksEdited, this, &ComponentEditor::blocksEdited);
        }
        m_blocks->setRule(fromUtf8(id), fromUtf8(model::textField(rule->fields, "title")),
                          fromUtf8(rule->attachments.at("blockly.json")));
        auto* tabs = new QTabWidget(m_content);
        tabs->setObjectName(QStringLiteral("ruleTabs"));
        tabs->setDocumentMode(true);
        tabs->addTab(m_blocks, tr("Blocks"));
        tabs->addTab(m_lua, tr("Lua"));
        m_blocks->show();
        tabs->setCurrentIndex(QSettings().value(QStringLiteral("editor/blocklyTab"), 0).toInt());
        connect(tabs, &QTabWidget::currentChanged, this, [](int index) {
            QSettings().setValue(QStringLiteral("editor/blocklyTab"), index);
        });
        m_code->addWidget(tabs, 1);
    } else {
        m_code->addWidget(m_lua, 1);
    }
    connectLanguageServer();
    if (m_lineRule == m_id && m_line > 0) {
        m_lua->goToLine(m_line);
    }
    m_lineRule.clear();
    m_line = 0;
}

void ComponentEditor::blocksEdited(const QString& ruleId, const QString& blocks)
{
    const std::string id = toUtf8(ruleId);
    const Component* rule = m_game ? m_game->find(id) : nullptr;
    if (!rule || !blockly::isBlocklyRule(*rule)) {
        return;
    }
    const std::string json = toUtf8(blocks);
    const blockly::BlocklyLua::Result made = blockly::BlocklyLua::shared().generate(json);
    std::vector<std::pair<std::string, std::string>> texts = {{"blockly.json", json}};
    if (made.ok) {
        texts.emplace_back("lua", made.lua);
    }
    // One step per change; one that follows within a second and a half belongs to it.
    if (id != m_blocksRule || !m_blocksClock.isValid() || m_blocksClock.elapsed() > 1500) {
        ++m_blocksStep;
    }
    m_blocksRule = id;
    m_blocksClock.restart();
    // Not a key the window rebuilds the form for: the blocks editor shows the change already.
    emitEdit(edit::setAttachments(
        *m_game, id, texts,
        text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Edit the blocks")),
        id + "/blockly.json#" + std::to_string(m_blocksStep)));
    if (id != m_id || !m_lua) {
        return;
    }
    m_filling = true;
    if (made.ok) {
        m_lua->setText(fromUtf8(made.lua));
    }
    m_filling = false;
    if (auto* note = m_content->findChild<QLabel*>(QStringLiteral("blocklyNote"))) {
        note->setStyleSheet(QString());
        note->setText(made.ok ? tr("This rule is built with blocks: its Lua is made from them at "
                                   "every change. To write the Lua by hand, make it a Lua rule.")
                              : tr("This rule is built with blocks, but they make no Lua: %1")
                                    .arg(fromUtf8(made.error)));
    }
    if (auto* button = m_content->findChild<QPushButton*>(QStringLiteral("luaFromBlocks"))) {
        button->hide();
    }
}

void ComponentEditor::connectLanguageServer()
{
    const RunSettings settings = loadRunSettings();
    const QString program = LuaLanguageServer::find(settings.luaLanguageServer);
    if (program.isEmpty()) {
        return;
    }
    // PPUC's game kit beside the ppuc-pinmame Run starts (ppuc/lua/kit when it is staged).
    const std::filesystem::path kit = kitFolderBesidePpuc(settings);
    const lsp::Workspace workspace = lsp::luaWorkspace(*m_game, m_id, kit);
    const std::string key = m_game->projectId() + "-" + workspace.variantId;
    const QString folder =
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
            .filePath(QStringLiteral("lsp/") + fromUtf8(key));
    QDir().mkpath(folder);
    const std::vector<std::string> changed =
        lsp::writeWorkspace(workspace, std::filesystem::path(toUtf8(folder)));
    m_serverFiles.clear();
    for (const lsp::WorkspaceFile& file : workspace.files) {
        if (!file.ruleId.empty()) {
            m_serverFiles.emplace_back(file.path, file.ruleId);
        }
    }

    if (!m_server || key != m_serverKey || !m_server->isRunning()) {
        delete m_server;
        m_server = new LuaLanguageServer(this);
        m_serverKey = key;
        // Said above the rule; the editor goes on with its own checks.
        connect(m_server, &LuaLanguageServer::failed, this, [this](const QString& message) {
            if (m_issues) {
                m_issues->setText(message);
                m_issues->show();
            }
        });
        if (!m_server->start(program, folder)) {
            delete m_server;
            m_server = nullptr;
            return;
        }
    } else if (!changed.empty()) {
        QStringList paths;
        for (const std::string& path : changed) {
            paths << fromUtf8(path);
        }
        m_server->filesChanged(paths);
    }
    const std::string path = lsp::fileOfRule(workspace, m_id);
    if (path.empty()) {
        return;
    }
    m_lua->setLanguageServer(m_server, fromUtf8(path));
    connect(m_lua, &LuaEditor::definitionRequested, this, [this](const QString& file, int line) {
        for (const auto& [path, rule] : m_serverFiles) {
            if (fromUtf8(path) == file) {
                m_lineRule = rule;
                m_line = line;
                Q_EMIT openRequested(rule);
                return;
            }
        }
        // Not a rule: ppuc's API, or the game kit, which the project does not hold.
        const QString where = file == QStringLiteral("library/ppuc.lua")
                                  ? tr("ppuc's API (the tool's definitions)")
                                  : tr("%1, outside the project").arg(QFileInfo(file).fileName());
        m_lua->showNote(tr("Defined in %1, line %2").arg(where).arg(line));
    });
}

void ComponentEditor::showLuaLine(int line)
{
    if (m_lua && line > 0) {
        m_lua->goToLine(line);
    }
}

void ComponentEditor::addEmNames()
{
    m_layout->addWidget(new QLabel(tr("<b>Names</b>"), m_content));
    auto* note = new QLabel(tr("Names the rules use for devices, so that they survive a rewire: "
                               "ppuc.game.coil(\"knocker\"), ppuc.game.switch(\"outhole\"), "
                               "ppuc.game.lamp(\"shootAgain\"). A coil's or switch's name "
                               "follows it when it is renumbered."),
                            m_content);
    note->setWordWrap(true);
    m_layout->addWidget(note);

    const std::string id = m_id;
    const std::string path = std::string(runtime::kGameGameYaml) + ".emGame.names";
    static const std::vector<std::pair<const char*, ComponentKind>> kinds = {
        {"coils", ComponentKind::Output}, {"switches", ComponentKind::Switch}, {"lamps", ComponentKind::Game}};
    auto* table = new QTableWidget(0, 3, m_content);
    table->setObjectName(QStringLiteral("emNames"));
    table->setHorizontalHeaderLabels({tr("Kind"), tr("Name"), tr("Number")});
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->hide();
    table->setMinimumHeight(160);
    auto addRow = [table](const QString& kind, const QString& name, const QString& number) {
        const int row = table->rowCount();
        table->insertRow(row);
        auto* box = new QComboBox(table);
        box->addItem(tr("coil"), QStringLiteral("coils"));
        box->addItem(tr("switch"), QStringLiteral("switches"));
        box->addItem(tr("lamp"), QStringLiteral("lamps"));
        box->setCurrentIndex(std::max(0, box->findData(kind)));
        table->setCellWidget(row, 0, box);
        table->setItem(row, 1, new QTableWidgetItem(name));
        table->setItem(row, 2, new QTableWidgetItem(number));
        return box;
    };
    m_filling = true;
    if (const Value* names = model::fieldAt(m_game->find(m_id)->fields, path); names && names->isMap()) {
        for (const auto& [kind, target] : kinds) {
            const Value* map = names->find(kind);
            if (!map || !map->isMap()) {
                continue;
            }
            for (const Value::Member& member : map->members()) {
                addRow(QString::fromLatin1(kind), fromUtf8(member.first),
                       referenceNumber(*m_game, member.second));
            }
        }
    }
    m_filling = false;
    // The table as the map: coils and switches as references, lamps as numbers; a row without
    // a name or a number is not written.
    auto commit = [this, table, id, path] {
        const Value* old = model::fieldAt(m_game->find(m_id)->fields, path);
        Value names = old && old->isMap() ? *old : Value::map();
        for (const auto& [kind, target] : kinds) {
            names.remove(kind);
        }
        for (int row = 0; row < table->rowCount(); ++row) {
            const auto* box = qobject_cast<QComboBox*>(table->cellWidget(row, 0));
            const QTableWidgetItem* name = table->item(row, 1);
            const QTableWidgetItem* number = table->item(row, 2);
            bool ok = false;
            const qlonglong value = number ? number->text().trimmed().toLongLong(&ok) : 0;
            const std::string key = name ? toUtf8(name->text().trimmed()) : std::string();
            if (!box || key.empty() || !ok) {
                continue;
            }
            const std::string kind = toUtf8(box->currentData().toString());
            Value* map = names.find(kind);
            if (!map) {
                map = &names.set(kind, Value::map());
            }
            map->set(key, kind == "lamps" ? Value::integer(value)
                                          : referenceOf(*m_game, value,
                                                        kind == "coils" ? ComponentKind::Output
                                                                        : ComponentKind::Switch));
        }
        emitEdit(edit::setField(*m_game, id, path,
                                names.isEmpty() ? std::nullopt : std::optional<Value>(names)));
    };
    connect(table, &QTableWidget::itemChanged, this, [this, commit](QTableWidgetItem*) {
        if (!m_filling) {
            commit();
        }
    });
    for (int row = 0; row < table->rowCount(); ++row) {
        connect(qobject_cast<QComboBox*>(table->cellWidget(row, 0)), &QComboBox::activated, this,
                [commit](int) { commit(); });
    }
    m_layout->addWidget(table);

    auto* buttons = new QWidget(m_content);
    auto* row = new QHBoxLayout(buttons);
    row->setContentsMargins(0, 0, 0, 0);
    auto* add = new QPushButton(tr("Add Name"), buttons);
    auto* remove = new QPushButton(tr("Remove Name"), buttons);
    row->addWidget(add);
    row->addWidget(remove);
    row->addStretch(1);
    connect(add, &QPushButton::clicked, this, [this, table, addRow, commit] {
        m_filling = true;
        QComboBox* box = addRow(QStringLiteral("coils"), QString(), QString());
        m_filling = false;
        connect(box, &QComboBox::activated, this, [commit](int) { commit(); });
        table->editItem(table->item(table->rowCount() - 1, 1));
    });
    connect(remove, &QPushButton::clicked, this, [table, commit] {
        if (table->currentRow() >= 0) {
            table->removeRow(table->currentRow());
            commit();
        }
    });
    m_layout->addWidget(buttons);
}

std::vector<ComponentEditor::Monitor> ComponentEditor::monitorsOf(const model::Game& game)
{
    std::vector<Monitor> result;
    const Value* list = game.game().fields.find("monitors");
    if (!list || !list->isList()) {
        return result;
    }
    for (const Value& item : list->items()) {
        Monitor monitor;
        monitor.screen = model::intField(item, "screen");
        monitor.name = fromUtf8(model::textField(item, "name"));
        monitor.width = model::intField(item, "width");
        monitor.height = model::intField(item, "height");
        result.push_back(monitor);
    }
    return result;
}

void ComponentEditor::addMonitors()
{
    auto* note = new QLabel(
        tr("The monitors of the machine, by the screen number ppuc gives them (0 the first). "
           "Usually the large backbox monitor with the translite, a B2S backglass or a PUP pack, "
           "and often a second one for a virtual DMD. The backbox screen and each game's virtual "
           "DMD choose from them by name; further monitors a PUP pack uses by itself. Not "
           "written to the game folder.\n"
           "PUP window: which of a PUP pack's windows the monitor shows. Exporting to a USB stick "
           "converts the PUP packs for these monitors: at their sizes, in the codec the Raspberry "
           "Pi below decodes in hardware. A window on no monitor is left out."),
        m_content);
    note->setWordWrap(true);
    m_layout->addWidget(note);

    const std::string id = m_game->game().id;
    auto* table = new QTableWidget(0, 5, m_content);
    table->setObjectName(QStringLiteral("monitors"));
    table->setHorizontalHeaderLabels(
        {tr("Screen"), tr("Name"), tr("Width"), tr("Height"), tr("PUP window")});
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->verticalHeader()->hide();
    // The PUP window a monitor shows (runtime::machinePupLayout()), a box in the last column.
    auto pupBox = [table](int row, const QString& window) {
        auto* box = new QComboBox(table);
        box->addItem(tr("None"), QString());
        box->addItem(tr("Backglass"), QStringLiteral("Backglass"));
        box->addItem(tr("Score view (FullDMD)"), QStringLiteral("ScoreView"));
        box->addItem(tr("Topper"), QStringLiteral("Topper"));
        box->setCurrentIndex(std::max(0, box->findData(window, Qt::UserRole,
                                                       Qt::MatchFixedString)));
        table->setCellWidget(row, 4, box);
        return box;
    };
    std::vector<QString> pupWindows;
    if (const Value* list = m_game->game().fields.find("monitors"); list && list->isList()) {
        for (const Value& item : list->items()) {
            // One per monitor, as monitorsOf() lists them.
            pupWindows.push_back(fromUtf8(model::textField(item, "pup")));
        }
    }
    std::size_t monitorIndex = 0;
    for (const Monitor& monitor : monitorsOf(*m_game)) {
        const int row = table->rowCount();
        table->insertRow(row);
        table->setItem(row, 0, new QTableWidgetItem(QString::number(monitor.screen)));
        table->setItem(row, 1, new QTableWidgetItem(monitor.name));
        table->setItem(row, 2, new QTableWidgetItem(
                                   monitor.width > 0 ? QString::number(monitor.width) : QString()));
        table->setItem(row, 3, new QTableWidgetItem(monitor.height > 0
                                                        ? QString::number(monitor.height)
                                                        : QString()));
        pupBox(row, monitorIndex < pupWindows.size() ? pupWindows[monitorIndex] : QString());
        ++monitorIndex;
    }
    auto commit = [this, table, id] {
        Value list = Value::list();
        for (int row = 0; row < table->rowCount(); ++row) {
            const auto text = [&](int column) {
                const QTableWidgetItem* item = table->item(row, column);
                return item ? item->text().trimmed() : QString();
            };
            bool numbered = false;
            const int screen = text(0).toInt(&numbered);
            if (!numbered || screen < 0) {
                continue;
            }
            Value monitor = Value::map();
            monitor.set("screen", Value::integer(screen));
            monitor.set("name", Value::string(toUtf8(text(1))));
            if (const int width = text(2).toInt(); width > 0) {
                monitor.set("width", Value::integer(width));
            }
            if (const int height = text(3).toInt(); height > 0) {
                monitor.set("height", Value::integer(height));
            }
            if (const auto* box = qobject_cast<QComboBox*>(table->cellWidget(row, 4))) {
                if (const QString window = box->currentData().toString(); !window.isEmpty()) {
                    monitor.set("pup", Value::string(toUtf8(window)));
                }
            }
            list.push(std::move(monitor));
        }
        emitEdit(edit::setField(*m_game, id, "monitors",
                                list.isEmpty() ? std::nullopt : std::optional<Value>(list)));
    };
    connect(table, &QTableWidget::itemChanged, this, [this, commit](QTableWidgetItem*) {
        if (!m_filling) {
            commit();
        }
    });
    for (int row = 0; row < table->rowCount(); ++row) {
        connect(qobject_cast<QComboBox*>(table->cellWidget(row, 4)), &QComboBox::activated, this,
                [commit](int) { commit(); });
    }
    m_layout->addWidget(table, 1);

    // The codec of the converted PUP packs (runtime::PupLayout::codec).
    auto* pi = new QWidget(m_content);
    auto* piRow = new QHBoxLayout(pi);
    piRow->setContentsMargins(0, 0, 0, 0);
    auto* codec = new QComboBox(pi);
    codec->setObjectName(QStringLiteral("pupCodec"));
    codec->addItem(tr("Raspberry Pi 4 or 5 (HEVC)"), QStringLiteral("hevc"));
    codec->addItem(tr("Raspberry Pi 3 or Zero 2 W (H.264)"), QStringLiteral("h264"));
    codec->setCurrentIndex(std::max(
        0, codec->findData(fromUtf8(model::textField(m_game->game().fields, "pupCodec")))));
    piRow->addWidget(new QLabel(tr("PUP videos for"), pi));
    piRow->addWidget(codec);
    piRow->addStretch(1);
    connect(codec, &QComboBox::activated, this, [this, codec, id](int) {
        const QString name = codec->currentData().toString();
        emitEdit(edit::setField(*m_game, id, "pupCodec",
                                name == QLatin1String("hevc")
                                    ? std::nullopt
                                    : std::optional<Value>(Value::string(toUtf8(name)))));
    });
    m_layout->addWidget(pi);

    auto* buttons = new QWidget(m_content);
    auto* row = new QHBoxLayout(buttons);
    row->setContentsMargins(0, 0, 0, 0);
    auto* add = new QPushButton(tr("Add Monitor"), buttons);
    add->setObjectName(QStringLiteral("addMonitor"));
    auto* remove = new QPushButton(tr("Remove Monitor"), buttons);
    row->addWidget(add);
    row->addWidget(remove);
    row->addStretch(1);
    connect(add, &QPushButton::clicked, this, [table, commit, pupBox] {
        int next = 0;
        for (int i = 0; i < table->rowCount(); ++i) {
            if (const QTableWidgetItem* item = table->item(i, 0)) {
                next = std::max(next, item->text().toInt() + 1);
            }
        }
        const QSignalBlocker blocker(table);
        const int index = table->rowCount();
        table->insertRow(index);
        table->setItem(index, 0, new QTableWidgetItem(QString::number(next)));
        table->setItem(index, 1,
                       new QTableWidgetItem(next == 0 ? tr("Backbox") : tr("DMD monitor")));
        table->setItem(index, 2, new QTableWidgetItem());
        table->setItem(index, 3, new QTableWidgetItem());
        connect(pupBox(index, QString()), &QComboBox::activated, table, [commit](int) {
            commit();
        });
        commit();
    });
    connect(remove, &QPushButton::clicked, this, [table, commit] {
        if (table->currentRow() >= 0) {
            table->removeRow(table->currentRow());
            commit();
        }
    });
    m_layout->addWidget(buttons);
}

void ComponentEditor::addSwitchGroups()
{
    auto* note = new QLabel(tr("Switches the Lua rules ask about together "
                               "(ppuc.switchGroupState). 'buttons' is ppuc's own group of the "
                               "cabinet buttons and is not listed here."),
                            m_content);
    note->setWordWrap(true);
    m_layout->addWidget(note);

    const std::string id = m_id;
    const std::string path = std::string(runtime::kGameIoBoards) + ".switchGroups";
    const Value* groups = model::fieldAt(m_game->find(m_id)->fields, path);
    auto* table = new QTableWidget(0, 2, m_content);
    table->setObjectName(QStringLiteral("switchGroups"));
    table->setHorizontalHeaderLabels({tr("Group"), tr("Switches")});
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->hide();
    if (groups && groups->isMap()) {
        for (const Value::Member& group : groups->members()) {
            const int row = table->rowCount();
            table->insertRow(row);
            table->setItem(row, 0, new QTableWidgetItem(fromUtf8(group.first)));
            // Switches are kept as references; shown and typed as their numbers.
            QStringList numbers;
            if (const Value* switches = group.second.find("switches"); switches && switches->isList()) {
                for (const Value& item : switches->items()) {
                    numbers << referenceNumber(*m_game, item);
                }
            }
            table->setItem(row, 1, new QTableWidgetItem(numbers.join(QStringLiteral(", "))));
        }
    }
    // The table as the map, keeping what else a group has; a group without switches or name is
    // not written.
    auto commit = [this, table, id, path] {
        const Value* old = model::fieldAt(m_game->find(m_id)->fields, path);
        Value map = Value::map();
        for (int row = 0; row < table->rowCount(); ++row) {
            const QTableWidgetItem* name = table->item(row, 0);
            const QTableWidgetItem* numbers = table->item(row, 1);
            const std::string key = name ? toUtf8(name->text().trimmed()) : std::string();
            std::optional<Value> list = numbers ? integerList(numbers->text()) : std::nullopt;
            if (key.empty() || !list || list->isEmpty()) {
                continue;
            }
            Value entry = old && old->find(key) && old->find(key)->isMap() ? *old->find(key)
                                                                            : Value::map();
            Value references = Value::list();
            for (const Value& number : list->items()) {
                references.push(referenceOf(*m_game, number.toInteger().value_or(0),
                                            ComponentKind::Switch));
            }
            entry.set("switches", std::move(references));
            map.set(key, std::move(entry));
        }
        emitEdit(edit::setField(*m_game, id, path,
                                map.isEmpty() ? std::nullopt : std::optional<Value>(map)));
    };
    connect(table, &QTableWidget::itemChanged, this, [this, commit](QTableWidgetItem*) {
        if (!m_filling) {
            commit();
        }
    });
    m_layout->addWidget(table);

    auto* buttons = new QWidget(m_content);
    auto* row = new QHBoxLayout(buttons);
    row->setContentsMargins(0, 0, 0, 0);
    auto* add = new QPushButton(tr("Add Group"), buttons);
    auto* remove = new QPushButton(tr("Remove Group"), buttons);
    row->addWidget(add);
    row->addWidget(remove);
    row->addStretch(1);
    connect(add, &QPushButton::clicked, this, [this, table] {
        // A group is written once it has a name and switches.
        m_filling = true;
        const int index = table->rowCount();
        table->insertRow(index);
        table->setItem(index, 0, new QTableWidgetItem(QStringLiteral("group%1").arg(index + 1)));
        table->setItem(index, 1, new QTableWidgetItem());
        m_filling = false;
        table->editItem(table->item(index, 1));
    });
    connect(remove, &QPushButton::clicked, this, [table, commit] {
        if (table->currentRow() >= 0) {
            table->removeRow(table->currentRow());
            commit();
        }
    });
    m_layout->addWidget(buttons);
}

void ComponentEditor::addCoilGiMappings()
{
    auto* note = new QLabel(tr("Williams System 11 drives GI strings from a coil: while the coil "
                               "is on, ppuc sets the GI string to the 'on' brightness, otherwise "
                               "to the 'off' one (0 to 8)."),
                            m_content);
    note->setWordWrap(true);
    m_layout->addWidget(note);

    const std::string id = m_id;
    const std::string path = std::string(runtime::kGameIoBoards) + ".coilGiMappings";
    const Value* mappings = model::fieldAt(m_game->find(m_id)->fields, path);
    const char* keys[] = {"coil", "gi", "onBrightness", "offBrightness"};
    auto* table = new QTableWidget(0, 4, m_content);
    table->setObjectName(QStringLiteral("coilGiMappings"));
    table->setHorizontalHeaderLabels({tr("Coil"), tr("GI string"), tr("On"), tr("Off")});
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->hide();
    if (mappings && mappings->isList()) {
        for (const Value& mapping : mappings->items()) {
            const int row = table->rowCount();
            table->insertRow(row);
            for (int column = 0; column < 4; ++column) {
                const Value* field = mapping.find(keys[column]);
                table->setItem(row, column,
                               new QTableWidgetItem(field ? fromUtf8(field->text()) : QString()));
            }
        }
    }
    auto commit = [this, table, id, path, keys] {
        Value list = Value::list();
        for (int row = 0; row < table->rowCount(); ++row) {
            Value mapping = Value::map();
            bool complete = true;
            for (int column = 0; column < 4; ++column) {
                const QTableWidgetItem* item = table->item(row, column);
                bool ok = false;
                const int number = item ? item->text().trimmed().toInt(&ok) : 0;
                if (!ok) {
                    complete = false;
                    break;
                }
                mapping.set(keys[column], Value::integer(number));
            }
            if (complete) {
                list.push(std::move(mapping));
            }
        }
        emitEdit(edit::setField(*m_game, id, path,
                                list.isEmpty() ? std::nullopt : std::optional<Value>(list)));
    };
    connect(table, &QTableWidget::itemChanged, this, [this, commit](QTableWidgetItem*) {
        if (!m_filling) {
            commit();
        }
    });
    m_layout->addWidget(table);

    auto* buttons = new QWidget(m_content);
    auto* row = new QHBoxLayout(buttons);
    row->setContentsMargins(0, 0, 0, 0);
    auto* add = new QPushButton(tr("Add Mapping"), buttons);
    auto* remove = new QPushButton(tr("Remove Mapping"), buttons);
    row->addWidget(add);
    row->addWidget(remove);
    row->addStretch(1);
    connect(add, &QPushButton::clicked, this, [this, table] {
        m_filling = true;
        const int index = table->rowCount();
        table->insertRow(index);
        const char* defaults[] = {"", "1", "8", "0"};
        for (int column = 0; column < 4; ++column) {
            table->setItem(index, column, new QTableWidgetItem(QString::fromLatin1(defaults[column])));
        }
        m_filling = false;
        table->editItem(table->item(index, 0));
    });
    connect(remove, &QPushButton::clicked, this, [table, commit] {
        if (table->currentRow() >= 0) {
            table->removeRow(table->currentRow());
            commit();
        }
    });
    m_layout->addWidget(buttons);
}

void ComponentEditor::addLampPlaces(const Component& matrix)
{
    auto* place = new QPushButton(tr("Positions From the Numbers"), m_content);
    place->setObjectName(QStringLiteral("placeLamps"));
    place->setToolTip(tr("Puts every lamp where its number is in the platform's lamp matrix, as "
                         "the machine was wired. For WPC, Williams System 3 to 11, Data East, "
                         "Whitestar and SAM."));
    place->setEnabled(!edit::placeMatrixLamps(*m_game, matrix.id).isEmpty());
    connect(place, &QPushButton::clicked, this,
            [this, id = matrix.id] { emitEdit(edit::placeMatrixLamps(*m_game, id)); });
    m_layout->addWidget(place, 0, Qt::AlignLeft);
}

void ComponentEditor::addWiring()
{
    // The exploded drawing of the wiring, to print and take to the machine.
    auto* diagram = new QPushButton(tr("Wiring Diagram..."), m_content);
    diagram->setObjectName(QStringLiteral("wiringDiagramButton"));
    diagram->setToolTip(tr("Every board with what is wired to it, in the wires' colors, the RS485 "
                           "bus and the power between the boards; to export as SVG or PDF."));
    connect(diagram, &QPushButton::clicked, this, &ComponentEditor::wiringDiagramRequested);
    m_layout->addWidget(diagram, 0, Qt::AlignLeft);
    // What to set on the RS485 bus: the master's end and each board's jumpers.
    QStringList bus;
    for (const model::BusNote& note : model::busNotes(*m_game)) {
        QString text = translated(note.text).toHtmlEscaped();
        if (note.board) {
            text = QStringLiteral("%1: %2").arg(componentLabel(*note.board).toHtmlEscaped(), text);
        }
        bus << (note.important ? QStringLiteral("<b>⚠ %1</b>").arg(text) : text);
    }
    if (!bus.isEmpty()) {
        auto* notes = new QLabel(QStringLiteral("<b>%1</b><br>%2").arg(tr("RS485 bus"), bus.join(QStringLiteral("<br>"))),
                                 m_content);
        notes->setObjectName(QStringLiteral("busNotes"));
        notes->setWordWrap(true);
        notes->setTextInteractionFlags(Qt::TextSelectableByMouse);
        m_layout->addWidget(notes);
    }
    // wiring.md of the machine, as File -> Wiring saves it.
    auto* view = new QTextBrowser(m_content);
    view->setObjectName(QStringLiteral("wiring"));
    view->setMarkdown(fromUtf8(runtime::wiringDocument(*m_game)));
    view->setOpenExternalLinks(false);
    m_layout->addWidget(view, 1);
}

bool ComponentEditor::showAllSettings()
{
    return QSettings().value(QStringLiteral("editor/allSettings")).toBool();
}

QCheckBox* ComponentEditor::makeShowAllToggle(int hidden)
{
    auto* showAll = new QCheckBox(hidden > 0 ? tr("Show all settings (%n more)", nullptr, hidden)
                                             : tr("Show all settings"),
                                  m_content);
    showAll->setObjectName(QStringLiteral("allSettings"));
    showAll->setChecked(showAllSettings());
    showAll->setToolTip(tr("Also the expert settings: paths the game folder implies, timings, "
                           "debouncing, firmware updates, rendering details."));
    connect(showAll, &QCheckBox::toggled, this, [this](bool checked) {
        QSettings().setValue(QStringLiteral("editor/allSettings"), checked);
        // Not from inside the box's own signal: the rebuild deletes it. The window adds or
        // shows or hides a variant's expert pages.
        QMetaObject::invokeMethod(
            this,
            [this] {
                Q_EMIT allSettingsChanged();
                rebuild();
            },
            Qt::QueuedConnection);
    });
    return showAll;
}

bool ComponentEditor::setMenuImage(const std::string& key, const runtime::LibraryEntry& entry)
{
    const Component* variant = m_game ? m_game->find(m_id) : nullptr;
    if (!variant || variant->kind != ComponentKind::Variant) {
        return false;
    }
    const std::string field = std::string(runtime::kGameIni) + ".Menu." + key;
    // A file of this game's folder already (the machine's or the variant's own): named as it is.
    if ((entry.owner.empty() || entry.owner == m_id) && !model::isProjectMedia(entry.place) &&
        entry.paths.size() == 1) {
        emitEdit(edit::setField(*m_game, m_id, field, Value::string(entry.place)));
        return true;
    }
    // Any other: into the variant's own files, menu/<name>.
    const std::string place = "menu/" + entry.name;
    std::vector<model::Asset> placed =
        runtime::placedAt(*m_game, entry, runtime::variantFilesPrefix(m_id) + place);
    if (placed.empty()) {
        return false;
    }
    emitEdit(edit::combine(
        text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Choose start menu picture")),
        {edit::setAsset(*m_game, runtime::variantFilesPrefix(m_id) + place,
                        std::move(placed.front())),
         edit::setField(*m_game, m_id, field, Value::string(place))}));
    return true;
}

bool ComponentEditor::setMenuImage(const std::string& key, const std::filesystem::path& file)
{
    const std::optional<std::string> bytes = io::readTextFile(file);
    if (!bytes || !m_game || !m_game->find(m_id)) {
        return false;
    }
    const std::string place = "menu/" + io::utf8FromPath(file.filename());
    if (!io::zipEntryIsSafe(place)) {
        return false;
    }
    model::Asset asset;
    asset.bytes = std::make_shared<const std::string>(*bytes);
    emitEdit(edit::combine(
        text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Choose start menu picture")),
        {edit::setAsset(*m_game, runtime::variantFilesPrefix(m_id) + place, std::move(asset)),
         edit::setField(*m_game, m_id, std::string(runtime::kGameIni) + ".Menu." + key,
                        Value::string(place))}));
    return true;
}

void ComponentEditor::addLibrary()
{
    auto* intro = new QLabel(tr("Every file of the project, once: ROMs, packs, pictures, videos, "
                                "sounds, music, backglasses, tables and documents. A pack is one "
                                "entry. The forms choose from here; Go There opens where a file "
                                "is used."),
                             m_content);
    intro->setWordWrap(true);
    m_layout->addWidget(intro);
    auto* browser = new AssetBrowser(m_game, {}, m_content);
    browser->setMinimumHeight(420);
    m_layout->addWidget(browser, 1);
    auto* buttons = new QHBoxLayout;
    auto* goThere = new QPushButton(tr("Go There"), m_content);
    goThere->setObjectName(QStringLiteral("goThere"));
    goThere->setEnabled(false);
    buttons->addWidget(goThere);
    buttons->addStretch(1);
    // In a widget of its own: the rebuild deletes the page's widgets, not nested layouts'.
    auto* row = new QWidget(m_content);
    row->setLayout(buttons);
    m_layout->addWidget(row);
    const auto go = [this](const runtime::LibraryEntry& entry) {
        const std::string gameId = m_game->game().id;
        const std::string owner = entry.owner.empty() ? gameId : entry.owner;
        switch (entry.role) {
        case runtime::AssetRole::SlideImage: {
            const std::string name =
                entry.place.substr(std::string(runtime::kSlidesFolder).size() + 1);
            for (const Component* slide : m_game->ofKind(ComponentKind::Slide)) {
                if (model::textField(slide->fields, "image") == name) {
                    Q_EMIT openRequested(slide->id);
                    return;
                }
            }
            Q_EMIT openPageRequested(gameId, "media");
            return;
        }
        case runtime::AssetRole::MenuImage:
            Q_EMIT openPageRequested(owner, "menu");
            return;
        case runtime::AssetRole::ProjectPicture:
            Q_EMIT openPageRequested(gameId, "playfield");
            return;
        default:
            Q_EMIT openPageRequested(owner, "media");
            return;
        }
    };
    connect(browser, &AssetBrowser::currentChanged, goThere,
            [browser, goThere] { goThere->setEnabled(browser->current().has_value()); });
    connect(goThere, &QPushButton::clicked, this, [browser, go] {
        if (const std::optional<runtime::LibraryEntry> entry = browser->current()) {
            go(*entry);
        }
    });
    connect(browser, &AssetBrowser::activated, this, go);
}

namespace {

// The kit beside the ppuc-pinmame Run starts (ppuc/lua/kit when it is staged): its API level for
// add-ons, 0 when it is not found.
int64_t kitLevelBesidePpuc()
{
    const std::filesystem::path kit = kitFolderBesidePpuc(loadRunSettings());
    return kit.empty() ? 0 : project::kitVersion(kit);
}

// The step from `before` to `after` for a kit add-on: its project media and the variant's
// kitAddons.
edit::Command kitAddonStep(const model::Game& before, const model::Game& after,
                           const std::string& variantId, text::Message label)
{
    std::vector<edit::Command> commands;
    const std::string folder = project::kProjectAddonsFolder;
    std::map<std::string, const model::Asset*> was;
    std::map<std::string, const model::Asset*> is;
    for (const model::Asset& asset : before.assets()) {
        if (asset.path.rfind(folder, 0) == 0) {
            was[asset.path] = &asset;
        }
    }
    for (const model::Asset& asset : after.assets()) {
        if (asset.path.rfind(folder, 0) == 0) {
            is[asset.path] = &asset;
        }
    }
    model::Game working = before;
    const auto apply = [&](edit::Command command) {
        edit::applyChanges(working, command, false);
        commands.push_back(std::move(command));
    };
    for (const auto& [path, asset] : was) {
        if (!is.count(path)) {
            apply(edit::setAsset(working, path, std::nullopt));
        }
    }
    for (const auto& [path, asset] : is) {
        apply(edit::setAsset(working, path, *asset));
    }
    if (const model::Component* variant = after.find(variantId)) {
        const value::Value* stored = model::fieldAt(variant->fields, "gameYaml.kitAddons");
        apply(edit::setField(working, variantId, "gameYaml.kitAddons",
                             stored ? std::optional<value::Value>(*stored) : std::nullopt));
    }
    return edit::combine(std::move(label), std::move(commands));
}

} // namespace

void ComponentEditor::addKitAddonFrom(const std::filesystem::path& source)
{
    model::Game after = *m_game;
    const project::KitAddonResult added =
        project::addKitAddon(after, source, after.find(m_id), kitLevelBesidePpuc());
    if (!added.ok) {
        QMessageBox::warning(this, tr("Kit Add-on"), translated(added.error));
        return;
    }
    if (!added.replaced.empty() &&
        QMessageBox::question(this, tr("Kit Add-on"),
                              tr("Replace the project's %1 %2 with %3?")
                                  .arg(fromUtf8(added.addon.name), fromUtf8(added.replaced),
                                       fromUtf8(added.addon.version))) != QMessageBox::Yes) {
        return;
    }
    emitEdit(kitAddonStep(*m_game, after, m_id,
                          text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Add kit add-on %1"),
                                        added.addon.name)));
}

void ComponentEditor::addKitAddons(const Component& variant)
{
    auto* box = new QGroupBox(tr("Kit add-ons"), m_content);
    box->setObjectName(QStringLiteral("kitAddons"));
    auto* layout = new QVBoxLayout(box);
    auto* note = new QLabel(
        tr("Lua on PPUC's game kit that the game carries in its folder (addons/), by PPUC or "
           "others: the project keeps one copy, each variant uses the ones checked."),
        box);
    note->setWordWrap(true);
    layout->addWidget(note);
    const std::vector<std::string> used = project::variantKitAddons(variant);
    const std::string variantId = variant.id;
    for (const project::KitAddon& addon : project::projectKitAddons(*m_game)) {
        auto* line = new QHBoxLayout;
        QString label = fromUtf8(addon.name + " " + addon.version);
        if (!addon.title.empty()) {
            label += QStringLiteral(" – ") + fromUtf8(addon.title);
        }
        auto* use = new QCheckBox(label, box);
        use->setObjectName(QStringLiteral("useKitAddon"));
        use->setProperty("addon", fromUtf8(addon.name));
        use->setChecked(std::find(used.begin(), used.end(), addon.name) != used.end());
        use->setToolTip(tr("%1, %2; needs the kit's level %3")
                            .arg(fromUtf8(addon.author), fromUtf8(addon.license))
                            .arg(addon.requiresKit));
        const std::string name = addon.name;
        connect(use, &QCheckBox::toggled, this, [this, name, variantId](bool on) {
            model::Game after = *m_game;
            if (model::Component* changed = after.find(variantId)) {
                project::setVariantKitAddon(*changed, name, on);
                const value::Value* stored = model::fieldAt(changed->fields, "gameYaml.kitAddons");
                emitEdit(edit::setField(*m_game, variantId, "gameYaml.kitAddons",
                                        stored ? std::optional<value::Value>(*stored)
                                               : std::nullopt));
            }
        });
        auto* remove = new QPushButton(tr("Remove"), box);
        remove->setObjectName(QStringLiteral("removeKitAddon"));
        connect(remove, &QPushButton::clicked, this, [this, name, variantId] {
            model::Game after = *m_game;
            text::Message error;
            if (!project::removeKitAddon(after, name, error)) {
                QMessageBox::warning(this, tr("Kit Add-on"), translated(error));
                return;
            }
            emitEdit(kitAddonStep(*m_game, after, variantId,
                                  text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                                  "Remove kit add-on %1"),
                                                name)));
        });
        line->addWidget(use, 1);
        line->addWidget(remove);
        layout->addLayout(line);
    }
    auto* buttons = new QHBoxLayout;
    auto* fromFolder = new QPushButton(tr("Add From Folder..."), box);
    fromFolder->setObjectName(QStringLiteral("addKitAddonFolder"));
    auto* fromZip = new QPushButton(tr("Add From Zip..."), box);
    fromZip->setObjectName(QStringLiteral("addKitAddonZip"));
    connect(fromFolder, &QPushButton::clicked, this, [this] {
        const QString folder = QFileDialog::getExistingDirectory(this, tr("Kit Add-on Folder"));
        if (!folder.isEmpty()) {
            addKitAddonFrom(io::pathFromUtf8(toUtf8(folder)));
        }
    });
    connect(fromZip, &QPushButton::clicked, this, [this] {
        const QString zip = QFileDialog::getOpenFileName(this, tr("Kit Add-on Archive"), QString(),
                                                         tr("Zip archives (*.zip)"));
        if (!zip.isEmpty()) {
            addKitAddonFrom(io::pathFromUtf8(toUtf8(zip)));
        }
    });
    buttons->addWidget(fromFolder);
    buttons->addWidget(fromZip);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    m_layout->addWidget(box);
}

void ComponentEditor::addVpxTable(const Component& component)
{
    for (const project::AssetKindInfo& info : project::assetKinds()) {
        addAssetBox(component, info.kind);
    }
}

void ComponentEditor::addAssetBox(const Component& component, project::AssetKind kind)
{
    // A file the machine plays with that never goes into git (project/AssetFields.h): the
    // machine's default and a variant's own, a copy in the project (in its tables folder, which
    // git ignores) or a reference to the file where it is; on a variant also deactivated.
    using project::AssetKind;
    using project::AssetSource;
    const project::AssetKindInfo& info = project::assetKindInfo(kind);
    const std::string key = info.key;
    const QString name = QString::fromLatin1(info.key);
    const QString Name = name.left(1).toUpper() + name.mid(1);
    QString title;
    QString purpose;
    switch (kind) {
    case AssetKind::VpxTable:
        title = tr("VPX Table");
        purpose = tr("The table every variant plays without one of its own, and the one From VPX "
                     "Table, Draw Underside and the other playfield buttons take.");
        break;
    case AssetKind::Backglass:
        title = tr("Backglass (directB2S)");
        purpose = tr("The backglass of every variant without one of its own: beside its table under "
                     "the table's name, as Visual Pinball X finds it.");
        break;
    case AssetKind::PupPack:
        title = tr("PUP Pack");
        purpose = tr("The PUP pack of every variant without one of its own, a folder: written below "
                     "pup/pupvideos/<ROM>/. A pack to edit is imported on a variant's Media page.");
        break;
    case AssetKind::AltSoundPack:
        title = tr("AltSound Pack");
        purpose = tr("The AltSound pack of every variant without one of its own, a folder: written "
                     "below pinmame/altsound/<ROM>/. A pack to edit is imported on a variant's Media "
                     "page.");
        break;
    case AssetKind::Rom:
        title = tr("ROM");
        purpose = tr("The ROM of every ROM variant without one of its own, a zip: written as "
                     "pinmame/roms/<ROM>.zip. A custom game has none unless it chooses one.");
        break;
    }
    auto* box = new QGroupBox(title, m_content);
    box->setObjectName(name);
    auto* layout = new QVBoxLayout(box);
    const bool variant = component.kind == ComponentKind::Variant;
    const std::optional<std::filesystem::path> project = MainWindow::currentProjectPath();
    bool deactivated = false;
    const std::optional<std::filesystem::path> path =
        project::assetFieldPath(component, kind, project, &deactivated);
    const Value* stored = component.fields.find(key);
    const bool hasField = stored != nullptr && !stored->isNull();
    std::error_code code;
    const bool found = path && std::filesystem::exists(*path, code);
    const bool copied = found && project && project::isCopiedTable(*path, *project);
    const QString value = path ? fromUtf8(model::textField(component.fields, key)).toHtmlEscaped() : QString();
    auto filesText = [](const std::vector<std::string>& files) {
        const QString first = fromUtf8(files.front()).toHtmlEscaped();
        return files.size() == 1 ? first : tr("%1 and %2 more files").arg(first).arg(files.size() - 1);
    };
    QString text;
    if (deactivated && variant) {
        text = tr("<b>Deactivated:</b> none for this variant, whatever the machine has.");
    } else if (path && !found) {
        text = tr("<b>Not found:</b> %1").arg(value);
    } else if (path && copied) {
        text = tr("%1<br><i>A copy in the project.</i>").arg(value);
    } else if (path) {
        text = tr("%1<br><i>Referenced where it is, not in the project.</i>").arg(value);
    } else {
        const project::ResolvedAsset used = project::resolveAsset(*m_game, component.id, kind, project);
        switch (used.source) {
        case AssetSource::VariantFiles:
            text = tr("None set; the variant's own files: %1.").arg(filesText(used.files));
            break;
        case AssetSource::MachineField:
            text = tr("Inherited from the machine: %1.")
                       .arg(fromUtf8(model::textField(m_game->game().fields, key)).toHtmlEscaped());
            break;
        case AssetSource::MachineFiles:
            text = variant ? tr("Inherited from the machine's own files: %1.").arg(filesText(used.files))
                           : tr("None set; the machine's own files: %1.").arg(filesText(used.files));
            break;
        case AssetSource::Deactivated:
            text = tr("None set: a custom game plays without a ROM.");
            break;
        case AssetSource::VariantField:
        case AssetSource::None:
            if (kind == AssetKind::VpxTable && !variant) {
                const std::optional<std::filesystem::path> known = knownTable(*m_game, std::string());
                text = known ? tr("None set; the playfield buttons use %1.").arg(fromUtf8(io::utf8FromPath(*known)).toHtmlEscaped())
                             : tr("None set: the playfield buttons ask for a table.");
            } else {
                text = variant ? tr("None set: the machine's, if it has one.") : tr("None set.");
            }
            break;
        }
    }
    auto* shown = new QLabel(text, box);
    shown->setObjectName(name + QStringLiteral("Path"));
    shown->setWordWrap(true);
    shown->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(shown);
    if (kind == AssetKind::Rom && variant) {
        if (const std::optional<text::Message> problem = project::romProblem(*m_game, component.id, project)) {
            auto* warning = new QLabel(QStringLiteral("⚠ ") + translated(*problem), box);
            warning->setObjectName(QStringLiteral("romProblem"));
            warning->setWordWrap(true);
            warning->setStyleSheet(QStringLiteral("color: #c06000;"));
            layout->addWidget(warning);
        }
    }
    auto* note = new QLabel(variant ? tr("The machine's, unless one is chosen here; Deactivate: none for "
                                         "this variant.")
                                    : purpose + QLatin1Char(' ') +
                                          tr("A copy in the project travels with its folder, never "
                                             "into git; a reference points at the file where it is, "
                                             "and Save As can embed a copy."),
                            box);
    note->setWordWrap(true);
    note->setEnabled(false);
    layout->addWidget(note);
    auto* buttons = new QHBoxLayout;
    auto* choose = new QPushButton(tr("Choose..."), box);
    choose->setObjectName(QStringLiteral("choose") + Name);
    const std::string id = component.id;
    const bool folder = info.folder;
    connect(choose, &QPushButton::clicked, this, [this, id, key, path, kind, folder] {
        const std::optional<std::filesystem::path> project = MainWindow::currentProjectPath();
        const QString start = path ? fromUtf8(io::utf8FromPath(path->parent_path()))
                                   : fromUtf8(io::utf8FromPath(MainWindow::currentProjectFolder().value_or(std::filesystem::path())));
        QString chosen;
        switch (kind) {
        case project::AssetKind::VpxTable:
            chosen = QFileDialog::getOpenFileName(this, tr("Choose a VPX Table"), start,
                                                  tr("Visual Pinball X tables (*.vpx);;All files (*)"));
            break;
        case project::AssetKind::Backglass:
            chosen = QFileDialog::getOpenFileName(this, tr("Choose a B2S Backglass"), start,
                                                  tr("B2S backglasses (*.directb2s);;All files (*)"));
            break;
        case project::AssetKind::Rom:
            chosen = QFileDialog::getOpenFileName(this, tr("Choose a ROM"), start,
                                                  tr("ROMs (*.zip);;All files (*)"));
            break;
        case project::AssetKind::PupPack:
        case project::AssetKind::AltSoundPack:
            chosen = QFileDialog::getExistingDirectory(
                this, kind == project::AssetKind::PupPack ? tr("Choose a PUP Pack's Folder")
                                                          : tr("Choose an AltSound Pack's Folder"),
                start);
            break;
        }
        (void)folder;
        if (chosen.isEmpty()) {
            return;
        }
        const QByteArray utf8 = chosen.toUtf8();
        const std::filesystem::path file =
            io::pathFromUtf8(std::string(utf8.constData(), static_cast<std::size_t>(utf8.size())));
        // In the project already, or no project folder to copy it to: referenced.
        const bool inProject = project && project::tableValue(file, project) != io::utf8FromPath(file.generic_string());
        if (!project || inProject) {
            setTableFile(id, key, file);
            return;
        }
        QMessageBox ask(QMessageBox::Question, tr("Copy or Reference?"),
                        tr("Copy %1 into the project, or reference it where it is?\n\nA copy "
                           "travels with the project folder (in its tables folder, which git "
                           "ignores). A reference keeps the file where it is; Save As can still "
                           "embed a copy.")
                            .arg(QFileInfo(chosen).fileName()),
                        QMessageBox::Cancel, this);
        QPushButton* copy = ask.addButton(tr("Copy Into the Project"), QMessageBox::AcceptRole);
        QPushButton* reference = ask.addButton(tr("Reference Where It Is"), QMessageBox::AcceptRole);
        ask.setDefaultButton(copy);
        ask.exec();
        if (ask.clickedButton() == copy) {
            copyTableFile(id, key, file);
        } else if (ask.clickedButton() == reference) {
            setTableFile(id, key, file);
        }
    });
    buttons->addWidget(choose);
    if (found && !copied && project &&
        project::tableValue(*path, project) == io::utf8FromPath(path->generic_string())) {
        // A reference outside the project: copied in at any time.
        auto* copyIn = new QPushButton(tr("Copy Into the Project"), box);
        copyIn->setObjectName(QStringLiteral("copy") + Name);
        const std::filesystem::path file = *path;
        connect(copyIn, &QPushButton::clicked, this, [this, id, key, file] { copyTableFile(id, key, file); });
        buttons->addWidget(copyIn);
    }
    auto* clear = new QPushButton(variant ? tr("Inherit") : tr("Clear"), box);
    clear->setObjectName(QStringLiteral("clear") + Name);
    clear->setEnabled(hasField);
    clear->setToolTip(variant ? tr("Takes the variant's choice off: the machine's again. A copy in the "
                                   "project stays in its tables folder.")
                              : tr("Takes it off; a copy in the project stays in its tables folder."));
    connect(clear, &QPushButton::clicked, this, [this, id, key] { setTableFile(id, key, std::nullopt); });
    buttons->addWidget(clear);
    if (variant) {
        auto* off = new QPushButton(tr("Deactivate"), box);
        off->setObjectName(QStringLiteral("deactivate") + Name);
        off->setEnabled(!deactivated);
        off->setToolTip(tr("None for this variant, whatever the machine has."));
        connect(off, &QPushButton::clicked, this, [this, id, kind] { setAssetDeactivated(id, kind); });
        buttons->addWidget(off);
    }
    buttons->addStretch(1);
    layout->addLayout(buttons);
    if (!project) {
        auto* unsaved = new QLabel(tr("Save the project to copy a file into it."), box);
        unsaved->setWordWrap(true);
        unsaved->setEnabled(false);
        layout->addWidget(unsaved);
    }
    m_fields->addWidget(box);
}

void ComponentEditor::setAssetDeactivated(const std::string& id, project::AssetKind kind)
{
    if (!m_game) {
        return;
    }
    emitEdit(edit::setField(*m_game, id, project::assetKindInfo(kind).key, Value::boolean(false)));
    QTimer::singleShot(0, this, [this] {
        if (!m_filling) {
            rebuild();
        }
    });
}

void ComponentEditor::setTableFile(const std::string& id, const std::string& key,
                                   const std::optional<std::filesystem::path>& file)
{
    if (!m_game) {
        return;
    }
    emitEdit(edit::setField(*m_game, id, key,
                            file ? std::optional<Value>(Value::string(tableFieldValue(*file))) : std::nullopt));
    QTimer::singleShot(0, this, [this] {
        if (!m_filling) {
            rebuild();
        }
    });
}

bool ComponentEditor::copyTableFile(const std::string& id, const std::string& key,
                                    const std::filesystem::path& file)
{
    const std::optional<std::filesystem::path> project = MainWindow::currentProjectPath();
    if (!m_game || !project) {
        return false;
    }
    text::Message error;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const std::optional<std::filesystem::path> copy = project::copyTableIntoProject(file, *project, &error);
    QApplication::restoreOverrideCursor();
    if (!copy) {
        QMessageBox::warning(this, tr("Table Not Copied"), translated(error));
        return false;
    }
    setTableFile(id, key, *copy);
    return true;
}

void ComponentEditor::addHandbooks(const Component& component)
{
    auto* box = new QGroupBox(tr("Handbooks"), m_content);
    box->setObjectName(QStringLiteral("handbooks"));
    auto* form = new QFormLayout(box);
    const auto row = [this, box, form](const QString& label, const std::string& path,
                                       const QString& missing) {
        if (path.empty()) {
            auto* note = new QLabel(missing, box);
            note->setWordWrap(true);
            note->setEnabled(false);
            form->addRow(label, note);
            return;
        }
        auto* open = new QPushButton(
            tr("Open %1").arg(fromUtf8(path.substr(path.rfind('/') + 1))), box);
        open->setObjectName(QStringLiteral("openHandbook"));
        open->setProperty("path", fromUtf8(path));
        connect(open, &QPushButton::clicked, this, [this, path, label] {
            if (m_game) {
                openProjectDocument(this, *m_game, path, label);
            }
        });
        auto* line = new QHBoxLayout;
        line->addWidget(open);
        line->addStretch(1);
        form->addRow(label, line);
    };
    const QString noPlayerHandbook =
        tr("None yet: a HANDBOOK.md among the variant's own files (its Media page) is its "
           "player handbook, how its game plays.");
    if (component.kind == ComponentKind::Variant) {
        row(tr("Player's handbook"), runtime::playerHandbook(*m_game, component.id),
            noPlayerHandbook);
    } else {
        const std::vector<std::string> author = runtime::authorHandbooks(*m_game);
        if (author.empty()) {
            row(tr("Author's handbook"), {},
                tr("None yet: a Markdown file among the Other Documents on Manual and Sources is "
                   "the author's handbook, how the game is made."));
        }
        for (const std::string& path : author) {
            row(tr("Author's handbook"), path, {});
        }
        for (const Component* variant : runtime::variants(*m_game)) {
            row(tr("Player's handbook of %1").arg(componentLabel(*variant)),
                runtime::playerHandbook(*m_game, variant->id), noPlayerHandbook);
        }
    }
    m_layout->addWidget(box);
}

void ComponentEditor::addOverview()
{
    auto* intro = new QLabel(tr("The way to a game that runs, step by step. Each step says what "
                                "it still lacks and what the checks found; Open goes there."),
                             m_content);
    intro->setWordWrap(true);
    m_layout->addWidget(intro);
    m_overview = new QWidget(m_content);
    m_overview->setObjectName(QStringLiteral("overview"));
    new QVBoxLayout(m_overview);
    m_overview->layout()->setContentsMargins(0, 0, 0, 0);
    m_layout->addWidget(m_overview);
    fillOverview({});
}

void ComponentEditor::fillOverview(const std::vector<validate::Issue>& issues)
{
    if (!m_overview || !m_game) {
        return;
    }
    auto* layout = qobject_cast<QVBoxLayout*>(m_overview->layout());
    QLayoutItem* item = nullptr;
    while ((item = layout->takeAt(0)) != nullptr) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    using validate::Missing;
    using validate::Step;
    const std::string gameId = m_game->game().id;
    int number = 0;
    for (const validate::ChecklistStep& step : validate::checklist(*m_game, issues)) {
        ++number;
        QString title;
        QString what;
        QString count;
        switch (step.step) {
        case Step::Machine:
            title = tr("Machine");
            what = tr("The platform and the boards.");
            count = tr("%n board(s)", nullptr, step.count);
            break;
        case Step::Wiring:
            title = tr("Wiring");
            what = tr("The switches, coils, flashers and LEDs on the boards.");
            count = tr("%n device(s)", nullptr, step.count);
            break;
        case Step::Games:
            title = tr("Games");
            what = tr("The games the machine runs: its original ROM, custom games in Lua.");
            count = tr("%n variant(s)", nullptr, step.count);
            break;
        case Step::TestRun:
            title = tr("Test run");
            what = tr("Play it on the desk without boards, on the boards through a USB-RS485 "
                      "adapter, or a custom game in Visual Pinball X.");
            break;
        }
        // The step's name as a heading inside its box: a group box's title is too small to
        // tell the steps apart.
        auto* box = new QGroupBox(m_overview);
        box->setObjectName(QStringLiteral("step%1").arg(number));
        auto* boxLayout = new QVBoxLayout(box);
        auto* heading = new QLabel(tr("%1. %2").arg(number).arg(title), box);
        heading->setObjectName(QStringLiteral("heading"));
        QFont headingFont = heading->font();
        headingFont.setBold(true);
        headingFont.setPointSizeF(headingFont.pointSizeF() * 1.4);
        heading->setFont(headingFont);
        boxLayout->addWidget(heading);
        auto* description = new QLabel(what, box);
        description->setWordWrap(true);
        boxLayout->addWidget(description);

        QStringList state;
        for (const Missing missing : step.missing) {
            switch (missing) {
            case Missing::Platform:
                state << tr("No platform yet: choose it on the machine's page.");
                break;
            case Missing::Boards:
                state << tr("No boards yet: add them from the machine's menu, or let New Game "
                            "From the Manual make them.");
                break;
            case Missing::Switches:
                state << tr("No switches yet.");
                break;
            case Missing::Outputs:
                state << tr("No outputs yet.");
                break;
            case Missing::Variants:
                state << tr("No game yet: add a variant.");
                break;
            case Missing::Rom:
                state << tr("An original ROM without its ROM: set it on the variant's page, and "
                            "add the file on its Media page.");
                break;
            case Missing::GameFlow:
                state << tr("A custom game whose game flow is off: Game Without ROM.");
                break;
            }
        }
        // The counts are links: the Issues list shows the step's errors, or its warnings.
        QStringList counts;
        const auto countLink = [](const QString& href, const QString& text) {
            return QStringLiteral("<a href=\"%1\">%2</a>").arg(href, text.toHtmlEscaped());
        };
        if (step.errors > 0) {
            counts << countLink(QStringLiteral("errors"), tr("%n error(s)", nullptr, step.errors));
        }
        if (step.warnings > 0) {
            counts << countLink(QStringLiteral("warnings"),
                                tr("%n warning(s)", nullptr, step.warnings));
        }
        const QString issues =
            counts.isEmpty() ? QString() : QStringLiteral(" ") + counts.join(QStringLiteral(", ")) +
                                               QStringLiteral(".");
        auto* status = new QLabel(box);
        status->setObjectName(QStringLiteral("status"));
        status->setWordWrap(true);
        if (step.step == Step::TestRun) {
            status->setText(tr("When the steps above are done."));
        } else if (step.done()) {
            status->setText(QStringLiteral("<b>%1</b> %2%3")
                                .arg(tr("Done."),
                                     (count + QStringLiteral(". ") + state.join(QLatin1Char(' ')))
                                         .trimmed()
                                         .toHtmlEscaped(),
                                     issues));
        } else {
            status->setText(QStringLiteral("<span style=\"color:#b02020\">%1%2</span>")
                                .arg((count + QStringLiteral(". ") + state.join(QLatin1Char(' ')))
                                         .trimmed()
                                         .toHtmlEscaped(),
                                     issues));
        }
        if (!counts.isEmpty()) {
            status->setToolTip(tr("Click a count to list just those issues."));
            const int stepNumber = static_cast<int>(step.step);
            connect(status, &QLabel::linkActivated, this, [this, stepNumber](const QString& link) {
                Q_EMIT stepIssuesRequested(stepNumber, link == QLatin1String("errors"));
            });
        }
        boxLayout->addWidget(status);
        // Not needed to run, but where the wiring and the rules start.
        if (step.step == Step::Machine && !model::hasOriginalManual(*m_game)) {
            auto* hint = new QLabel(
                QStringLiteral("<a href=\"sources\">%1</a>")
                    .arg(tr("No original manual yet: add it, and the rule sheets and tips found "
                            "for the game, on Manual and Sources.")
                             .toHtmlEscaped()),
                box);
            hint->setObjectName(QStringLiteral("manualHint"));
            hint->setWordWrap(true);
            connect(hint, &QLabel::linkActivated, this,
                    [this, gameId] { Q_EMIT openPageRequested(gameId, "sources"); });
            boxLayout->addWidget(hint);
        }

        auto* buttons = new QHBoxLayout;
        if (step.step == Step::TestRun) {
            auto* ppuc = new QPushButton(tr("Play With ppuc-pinmame..."), box);
            auto* vpx = new QPushButton(tr("Play In Visual Pinball X..."), box);
            connect(ppuc, &QPushButton::clicked, this, [this] { Q_EMIT playRequested(false); });
            connect(vpx, &QPushButton::clicked, this, [this] { Q_EMIT playRequested(true); });
            buttons->addWidget(ppuc);
            buttons->addWidget(vpx);
        } else {
            auto* open = new QPushButton(tr("Open"), box);
            open->setObjectName(QStringLiteral("open"));
            const std::string target = step.target;
            connect(open, &QPushButton::clicked, this, [this, target, gameId] {
                if (target.empty() || target == gameId) {
                    Q_EMIT openPageRequested(gameId, "machine");
                } else {
                    Q_EMIT openRequested(target);
                }
            });
            buttons->addWidget(open);
        }
        buttons->addStretch(1);
        boxLayout->addLayout(buttons);
        layout->addWidget(box);
    }
}

void ComponentEditor::addVariantDisplays(const Value* stored)
{
    // What the game uses of the machine's displays: the DMDs attached, each on unless the game
    // turns it off ([<section>] Enabled = 0 on the variant), and the backbox screen.
    const std::string id = m_id;
    const Value* machineIni = model::fieldAt(m_game->game().fields, runtime::kGameIni);
    auto* dmds = new QGroupBox(tr("The machine's DMDs this game uses"), m_content);
    dmds->setObjectName(QStringLiteral("variantDmds"));
    auto* dmdLayout = new QVBoxLayout(dmds);
    int attached = 0;
    for (const std::string& page : model::displayPages()) {
        const std::string section = page.substr(8);
        const auto& sections = model::dmdSections();
        if (std::find(sections.begin(), sections.end(), section) == sections.end() ||
            !model::dmdActive(machineIni, section)) {
            continue;
        }
        ++attached;
        const Value* own = model::fieldAt(
            m_game->find(id)->fields, std::string(runtime::kGameIni) + "." + section + ".Enabled");
        const bool off = own && own->isScalar() && (own->text() == "0" || own->text() == "false");
        auto* uses = new QCheckBox(pageTitle(page), dmds);
        uses->setObjectName(QStringLiteral("ini.%1.Enabled").arg(fromUtf8(section)));
        uses->setChecked(!off);
        connect(uses, &QCheckBox::toggled, this, [this, id, section](bool checked) {
            emitEdit(edit::setField(
                *m_game, id, std::string(runtime::kGameIni) + "." + section + ".Enabled",
                checked ? std::nullopt
                        : std::optional<Value>(
                              Value::string(model::dmdEnabledText(section, false)))));
        });
        dmdLayout->addWidget(uses);
    }
    if (attached == 0) {
        auto* none = new QLabel(tr("The machine has no DMD attached (the machine's Displays)."),
                                dmds);
        none->setWordWrap(true);
        dmdLayout->addWidget(none);
    }
    m_layout->addWidget(dmds);

    // The backbox screen: a virtual DMD on it (an original ROM's), the scoreboard (a custom
    // game's, from its scoreboard/ folder), the translite, B2S or PUP otherwise.
    auto* screen = new QGroupBox(tr("The backbox screen"), m_content);
    auto* screenLayout = new QVBoxLayout(screen);
    auto* virtualDmd = new QCheckBox(tr("Show a virtual DMD on it"), screen);
    virtualDmd->setObjectName(QStringLiteral("ini.VirtualDMD.Enabled"));
    QFont bold = virtualDmd->font();
    bold.setBold(true);
    virtualDmd->setFont(bold);
    virtualDmd->setChecked(model::dmdActive(stored, "VirtualDMD"));
    virtualDmd->setToolTip(tr("Writes [VirtualDMD] Enabled for this game. Its place and look "
                              "are below."));
    connect(virtualDmd, &QCheckBox::toggled, this, [this, id](bool checked) {
        emitEdit(edit::setField(*m_game, id,
                                std::string(runtime::kGameIni) + ".VirtualDMD.Enabled",
                                Value::string(model::dmdEnabledText("VirtualDMD", checked))));
    });
    screenLayout->addWidget(virtualDmd);
    const model::Game resolved = runtime::resolveVariant(*m_game, id);
    const bool scoreboard =
        std::any_of(resolved.assets().begin(), resolved.assets().end(),
                    [](const model::Asset& asset) {
                        return asset.path == "scoreboard/scoreboard.yaml";
                    });
    auto* scoreboardNote = new QLabel(
        scoreboard ? tr("The game has a scoreboard (scoreboard/scoreboard.yaml): ppuc shows it on "
                        "the backbox screen.")
                   : tr("The game has no scoreboard (scoreboard/scoreboard.yaml)."),
        screen);
    scoreboardNote->setObjectName(QStringLiteral("scoreboardNote"));
    scoreboardNote->setWordWrap(true);
    screenLayout->addWidget(scoreboardNote);
    m_layout->addWidget(screen);
}

bool ComponentEditor::isIniPage(const std::string& page)
{
    return page == "display" || page.rfind("display:", 0) == 0 ||
           page == "sound" ||
           page == "attract" || page == "operation" || page == "packs" || page == "menu";
}

void ComponentEditor::addIniSettings()
{
    auto* note = new QLabel(tr("The settings ppuc-pinmame reads from the game folder's ppuc.ini. "
                               "A setting left empty is not written, and ppuc uses its own "
                               "default; the grey text is the value ppuc's reference file "
                               "gives as an example. Hover over a setting for what it does. "
                               "The settings in bold are the ones a game needs."),
                            m_content);
    note->setWordWrap(true);
    m_layout->addWidget(note);

    // Expert settings (model/IniTiers.h) only when asked for; a setting with a value is always
    // shown, so that nothing in effect is out of sight.
    const bool allSettings = showAllSettings();
    QCheckBox* showAll = makeShowAllToggle(0);
    m_layout->addWidget(showAll);

    const std::string id = m_id;
    const Value* stored = model::fieldAt(m_game->find(m_id)->fields, runtime::kGameIni);
    // The page's keys (model/IniPages.h): every key is on its page by task.

    // A DMD's page: whether it is active first, the box standing for its Enabled. A machine
    // may have several DMDs, and a virtual one besides.
    const auto& dmdList = model::dmdSections();
    const std::string dmdSection =
        m_page.rfind("display:", 0) == 0 ? m_page.substr(8) : std::string();
    const bool dmdPage = std::find(dmdList.begin(), dmdList.end(), dmdSection) != dmdList.end();
    if (dmdPage) {
        auto* active = new QCheckBox(tr("Attached: the machine has this display"), m_content);
        // Named as the field it writes, for an issue to find it.
        active->setObjectName(QStringLiteral("ini.%1.Enabled").arg(fromUtf8(dmdSection)));
        QFont bold = active->font();
        bold.setBold(true);
        active->setFont(bold);
        active->setChecked(model::dmdActive(stored, dmdSection));
        active->setToolTip(tr("Writes [%1] Enabled. Not set, ppuc's default applies: a ZeDMD on "
                              "USB is attached, the others are not. Each game says on its own "
                              "Displays page whether it uses it.")
                               .arg(fromUtf8(dmdSection)));
        connect(active, &QCheckBox::toggled, this, [this, id, dmdSection](bool checked) {
            emitEdit(edit::setField(
                *m_game, id, std::string(runtime::kGameIni) + "." + dmdSection + ".Enabled",
                Value::string(model::dmdEnabledText(dmdSection, checked))));
        });
        m_layout->addWidget(active);
    } else if (m_page == "display" &&
               m_game->find(m_id)->kind != ComponentKind::Variant) {
        auto* below = new QLabel(tr("The machine's displays are below Displays in the tree, each "
                                    "with whether it is attached; a machine may have several. "
                                    "Which of them a game uses, and whether it shows a virtual "
                                    "DMD on the backbox screen, is on the game's Displays page."),
                                 m_content);
        below->setWordWrap(true);
        m_layout->addWidget(below);
    } else if (m_page == "display") {
        addVariantDisplays(stored);
    }
    const auto& dmds = model::dmdSections();
    const auto isDmd = [&dmds](std::string_view section) {
        return std::find(dmds.begin(), dmds.end(), section) != dmds.end();
    };
    auto storedValue = [stored](std::string_view section, std::string_view key) -> const Value* {
        const Value* entries = stored ? stored->find(section) : nullptr;
        return entries && entries->isMap() ? entries->find(key) : nullptr;
    };
    // A variant's packs' and rules' switches follow from what it holds unless set: say what
    // the generator writes for them.
    std::map<std::string, QString> automatic;
    if (m_game->find(m_id)->kind == ComponentKind::Variant) {
        const model::Game resolved = runtime::resolveVariant(*m_game, m_id);
        const std::vector<runtime::DerivedIniKey> derived = runtime::derivedIniKeys(resolved);
        const std::vector<std::tuple<const char*, runtime::DerivedReason, QString, QString>>
            reasons = {
                {"AltSound", runtime::DerivedReason::AltSoundPack,
                 tr("the variant has an AltSound pack"), tr("no AltSound pack")},
                {"PUP", runtime::DerivedReason::PupPack, tr("the variant has a PUP pack"),
                 tr("no PUP pack")},
                {"AltColor", runtime::DerivedReason::Colorization,
                 tr("the variant has a colorization"), tr("no colorization")},
                {"B2S", runtime::DerivedReason::Backglass, tr("the variant has a backglass"),
                 tr("no backglass")},
                {"Rules", runtime::DerivedReason::Rules, tr("the variant has rules"),
                 tr("no rules")},
            };
        for (const auto& [key, reason, present, absent] : reasons) {
            const bool on = std::any_of(derived.begin(), derived.end(),
                                        [reason = reason](const runtime::DerivedIniKey& entry) {
                                            return entry.reason == reason;
                                        });
            automatic[std::string("Runtime.") + key] =
                on ? tr("automatic: true, %1").arg(present)
                   : tr("automatic: not written, %1").arg(absent);
        }
    }
    auto addKey = [&](QFormLayout* form, const std::string& section, const std::string& key,
                      const model::IniKey* spec) {
        const std::string path = std::string(runtime::kGameIni) + "." + section + "." + key;
        const Value* value = storedValue(section, key);
        const QString current = value && value->isScalar() ? fromUtf8(value->text()) : QString();
        auto set = [this, id, path](const QString& text) {
            emitEdit(edit::setField(*m_game, id, path,
                                    text.isEmpty()
                                        ? std::nullopt
                                        : std::optional<Value>(Value::string(toUtf8(text)))));
        };
        QWidget* widget = nullptr;
        std::vector<std::string_view> options;
        if (spec && spec->kind == model::IniKind::Flag) {
            options = {"true", "false"};
        } else if (spec && spec->kind == model::IniKind::Bool01) {
            options = {"1", "0"};
        } else if (spec) {
            options = spec->choices;
        }
        const auto automaticText = automatic.find(section + "." + key);
        // A screen number: one of the machine's monitors, by name.
        const std::vector<Monitor> monitors = monitorsOf(*m_game);
        if (key == "Screen" && (section == "Translite" || section == "VirtualDMD") &&
            !monitors.empty()) {
            auto* box = new QComboBox(m_content);
            box->addItem(spec && !spec->example.empty()
                             ? tr("(not set; example: %1)").arg(fromView(spec->example))
                             : tr("(not set)"),
                         QString());
            for (const Monitor& monitor : monitors) {
                QString label = tr("%1: %2").arg(monitor.screen).arg(monitor.name);
                if (monitor.width > 0 && monitor.height > 0) {
                    label += QStringLiteral(" (%1x%2)").arg(monitor.width).arg(monitor.height);
                }
                box->addItem(label, QString::number(monitor.screen));
            }
            if (!current.isEmpty() && box->findData(current) < 0) {
                box->addItem(tr("%1: not among the monitors").arg(current), current);
            }
            box->setCurrentIndex(std::max(0, box->findData(current)));
            connect(box, &QComboBox::currentIndexChanged, this,
                    [set, box](int) { set(box->currentData().toString()); });
            widget = box;
        } else if (!options.empty()) {
            auto* box = new QComboBox(m_content);
            box->addItem(automaticText != automatic.end()
                             ? QStringLiteral("(%1)").arg(automaticText->second)
                         : spec && !spec->example.empty()
                             ? tr("(not set; example: %1)").arg(fromView(spec->example))
                             : tr("(not set)"),
                         QString());
            for (const std::string_view option : options) {
                box->addItem(fromView(option), fromView(option));
            }
            if (!current.isEmpty() && box->findData(current) < 0) {
                box->addItem(current, current);
            }
            box->setCurrentIndex(std::max(0, box->findData(current)));
            connect(box, &QComboBox::currentIndexChanged, this,
                    [set, box](int) { set(box->currentData().toString()); });
            widget = box;
        } else {
            auto* line = new QLineEdit(current, m_content);
            if (spec && !spec->example.empty()) {
                line->setPlaceholderText(tr("not set; example: %1").arg(fromView(spec->example)));
            } else {
                line->setPlaceholderText(tr("not set"));
            }
            if (spec && spec->kind == model::IniKind::Integer) {
                line->setValidator(new QRegularExpressionValidator(
                    QRegularExpression(QStringLiteral("-?\\d*")), line));
            } else if (spec && spec->kind == model::IniKind::Decimal) {
                line->setValidator(new QRegularExpressionValidator(
                    QRegularExpression(QStringLiteral("-?\\d*(\\.\\d*)?")), line));
            }
            connect(line, &QLineEdit::textEdited, this, set);
            widget = line;
        }
        widget->setObjectName(fromUtf8(path));
        if (spec) {
            widget->setToolTip(fromView(spec->description));
        }
        auto* label = new QLabel(fromUtf8(key), m_content);
        if (model::iniTier(section, key) == model::IniTier::Important) {
            QFont bold = label->font();
            bold.setBold(true);
            label->setFont(bold);
        }
        // A start menu card's pictures: chosen from the library too.
        if (section == "Menu" && (key == "Image" || key == "SelectedImage")) {
            auto* row = new QWidget(m_content);
            auto* rowLayout = new QHBoxLayout(row);
            rowLayout->setContentsMargins(0, 0, 0, 0);
            widget->setParent(row);
            rowLayout->addWidget(widget, 1);
            auto* choose = new QPushButton(tr("Choose..."), row);
            choose->setObjectName(fromUtf8(path) + QStringLiteral(".choose"));
            connect(choose, &QPushButton::clicked, this, [this, key] {
                const AssetPicker::Choice choice = AssetPicker::choose(
                    m_game, {runtime::AssetType::Image}, tr("Start Menu Card Picture"),
                    tr("Images (*.png *.jpg *.jpeg *.bmp *.webp);;All files (*)"), this);
                if (choice.entry) {
                    setMenuImage(key, *choice.entry);
                } else if (choice.file) {
                    setMenuImage(key, *choice.file);
                }
            });
            rowLayout->addWidget(choose);
            form->addRow(label, row);
            return;
        }
        form->addRow(label, widget);
    };
    // A value that is ppuc's own (its reference's example) changes nothing: config-tool wrote
    // every key with its default, and those do not count as set.
    const auto hasValue = [&](std::string_view section, std::string_view key) {
        const Value* value = storedValue(section, key);
        if (!value || !value->isScalar() || value->text().empty()) {
            return false;
        }
        const auto spec =
            std::find_if(model::iniKeys().begin(), model::iniKeys().end(),
                         [&](const model::IniKey& entry) {
                             return entry.section == section && entry.key == key;
                         });
        return spec == model::iniKeys().end() || value->text() != spec->example;
    };

    // The machine's keys on the game, a game's on its variant (runtime/Variants.h).
    const bool variantKeys = m_game->find(m_id)->kind == ComponentKind::Variant;
    // A variant's start menu card is a page of its own.
    int hidden = 0;
    std::vector<const model::IniKey*> oneRun;
    for (const model::IniSection& section : model::iniSections()) {
        auto* box = new QGroupBox(iniSectionTitle(section.name), m_content);
        box->setToolTip(fromView(section.description));
        auto* form = new QFormLayout(box);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        for (const model::IniKey& key : model::iniKeys()) {
            if (model::iniGroup(key.section, key.key) != section.name ||
                runtime::isVariantIniKey(key.section, key.key) != variantKeys ||
                model::iniPage(key.section, key.key) != m_page) {
                continue;
            }
            // On a DMD's page the Active box stands for its Enabled.
            if (isDmd(key.section) && key.key == "Enabled") {
                continue;
            }
            const model::IniTier tier = model::iniTier(key.section, key.key);
            if (tier == model::IniTier::RunTime) {
                // Not part of a project: shown apart, and only when one is set anyway.
                if (hasValue(key.section, key.key)) {
                    oneRun.push_back(&key);
                }
                continue;
            }
            if (tier == model::IniTier::Expert && !allSettings &&
                !hasValue(key.section, key.key)) {
                ++hidden;
                continue;
            }
            addKey(form, std::string(key.section), std::string(key.key), &key);
        }
        if (form->rowCount() == 0) {
            delete box;
            continue;
        }
        m_layout->addWidget(box);
    }
    if (hidden > 0) {
        showAll->setText(tr("Show all settings (%n more)", nullptr, hidden));
    }
    showAll->setVisible(hidden > 0 || allSettings);
    if (!oneRun.empty()) {
        auto* box = new QGroupBox(tr("For one run only"), m_content);
        box->setObjectName(QStringLiteral("oneRunSettings"));
        auto* form = new QFormLayout(box);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        auto* why = new QLabel(tr("Diagnostics this project sets: they apply on every start of "
                                  "the machine. Clear them here, and choose them in the Play "
                                  "dialog for the run that needs them."),
                               box);
        why->setWordWrap(true);
        form->addRow(why);
        for (const model::IniKey* key : oneRun) {
            addKey(form, std::string(key->section), std::string(key->key), key);
            form->labelForField(form->itemAt(form->rowCount() - 1, QFormLayout::FieldRole)
                                    ->widget())
                ->setProperty("text", fromView("[" + std::string(key->section) + "] " +
                                               std::string(key->key)));
        }
        m_layout->addWidget(box);
    }

    // Keys the reference does not have (an older or newer ppuc, a key only libdmdutil reads): on
    // the machine's operation page or the variant's packs page.
    if (stored && stored->isMap() &&
        m_page == (variantKeys ? "packs" : "operation")) {
        QGroupBox* others = nullptr;
        QFormLayout* form = nullptr;
        for (const Value::Member& section : stored->members()) {
            if (!section.second.isMap()) {
                continue;
            }
            for (const Value::Member& entry : section.second.members()) {
                const bool known = std::any_of(
                    model::iniKeys().begin(), model::iniKeys().end(),
                    [&](const model::IniKey& key) {
                        return key.section == section.first && key.key == entry.first;
                    });
                if (known) {
                    continue;
                }
                if (!others) {
                    others = new QGroupBox(tr("Not in ppuc's reference"), m_content);
                    form = new QFormLayout(others);
                    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
                }
                addKey(form, section.first, entry.first, nullptr);
                form->labelForField(form->itemAt(form->rowCount() - 1, QFormLayout::FieldRole)
                                        ->widget())
                    ->setProperty("text", fromUtf8("[" + section.first + "] " + entry.first));
            }
        }
        if (others) {
            m_layout->addWidget(others);
        }
    }
}

} // namespace ppucconfig::app
