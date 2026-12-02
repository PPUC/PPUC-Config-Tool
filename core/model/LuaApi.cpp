#include "model/LuaApi.h"

namespace ppucconfig::model {

namespace {

using A = LuaArgument;

std::vector<LuaFunction> makeFunctions()
{
    std::vector<LuaFunction> functions = {
        // State.
        {"ppuc.switchState", "number", "Whether the switch is closed.", A::Switch},
        {"ppuc.lampState", "number", "Whether the lamp is on.", A::None},
        {"ppuc.coilState", "number", "Whether the coil is on.", A::None},
        {"ppuc.currentBall", "", "The ball in play, 0 outside a game."},
        {"ppuc.currentPlayer", "", "The player up, 0 outside a game."},
        {"ppuc.attractMode", "", "True while no game is in progress."},
        // Named states, timing and switch groups.
        {"ppuc.setState", "name [, durationMs]", "Sets a named state, for a time or until cleared."},
        {"ppuc.clearState", "name", "Clears a named state."},
        {"ppuc.stateActive", "name", "Whether the named state is set."},
        {"ppuc.onlyOnceEvery", "name, durationMs",
         "True at most once in the time, for rate-limiting a reaction."},
        {"ppuc.switchGroupState", "name", "Whether the switch group is closed."},
        {"ppuc.switchGroupClosing", "name", "Whether the group closes in the event being handled."},
        {"ppuc.switchGroupOpening", "name", "Whether the group opens in the event being handled."},
        // Trigger history and sequences.
        {"ppuc.triggerHistory", "id [, windowMs]", "How often the trigger fired in the window."},
        {"ppuc.triggerSequence", "windowMs, id1, id2, ...",
         "Whether the triggers fired in this order within the window."},
        // Outputs and integrations.
        {"ppuc.after", "delayMs, function", "Runs the function after the delay."},
        {"ppuc.pupTrigger", "source, id, value", "Sends a PinUP Player trigger."},
        {"ppuc.serumScene", "id", "Plays a Serum colorization scene."},
        {"ppuc.soundCommand", "cmd [, board]", "Sends a sound command to the AltSound pack."},
        {"ppuc.speech", "text", "Speaks the text."},
        {"ppuc.playSound", "file", "Plays a sound file of the game folder."},
        {"ppuc.scoreboardSet", "name, value", "Sets a value on the scoreboard."},
        {"ppuc.scoreboardCallout", "text | {text, spot, style, size, ms, effect, priority}",
         "Shows a callout on the scoreboard."},
        {"ppuc.gameVersion", "name, version",
         "Names the rules and their semantic version, e.g. (\"Trinity\", \"0.1.0\")."},
        {"ppuc.effectTrigger", "id | name, value", "Triggers board effects."},
        {"ppuc.suppressSwitch", "number",
         "Keeps the switch event being handled from the CPU (interceptor rules).", A::Switch},
        {"ppuc.sendSwitchToCpu", "number, state", "Sends a switch state to the CPU.", A::Switch},
        {"ppuc.pulseCoil", "number, durationMs", "Pulses the coil.", A::Coil},
        {"ppuc.setCoil", "number, on",
         "Holds the coil on until set off; power and maximum on-time stay the coil's.", A::Coil},
        {"ppuc.setLamp", "number, on",
         "Holds the lamp steady on or off over the engine; nil hands it back.", A::Lamp},
        {"ppuc.blinkLamp", "number, onMs, offMs", "Blinks the lamp.", A::Lamp},
        {"ppuc.stopBlinkLamp", "number", "Stops the lamp blinking.", A::Lamp},
        {"ppuc.ballSave", "durationMs", "Starts a ball save."},
        {"ppuc.suppressCoil", "number",
         "Keeps the coil activation being handled from firing (interceptor rules).", A::None},
        {"ppuc.isButtonSwitch", "number", "Whether the switch is a cabinet button.", A::Switch},
        {"ppuc.holdBallSearch", "[hold]", "Holds off the ball search, or releases it with false."},
        {"ppuc.setGiProgram", "string, colors, effect, periodMs", "Sets a GI string's colors."},
        {"ppuc.setLampColor", "number, color", "Sets an LED lamp's color.", A::Lamp},
        // Adjustments and machine memory.
        {"ppuc.defineAdjustment", "{name, label, default, choices | min, max, step, unit, about}",
         "Defines an operator adjustment; returns the value in force."},
        {"ppuc.adjustment", "name", "The adjustment's value, nil for an unknown name."},
        {"ppuc.nvGet", "name", "A value kept across games, or nil."},
        {"ppuc.nvSet", "name, value", "Keeps a number, boolean or string across games; nil forgets."},
        {"ppuc.excludeFromSwitchReport", "number, ...",
         "Leaves the switches out of the switch report.", A::Switch},
    };

    const std::vector<LuaFunction> game = {
        {"state", "", "GameCore's state."},
        {"inGame", "", "Whether a game is in progress."},
        {"attract", "", "Whether the machine is in attract mode."},
        {"players", "", "The number of players in the game."},
        {"player", "", "The player up."},
        {"ball", "", "The ball in play."},
        {"ballsPerGame", "", "Balls per game."},
        {"score", "[player]", "The player's score."},
        {"highScore", "", "The highest score of the game."},
        {"highPlayer", "", "The player with the highest score."},
        {"tilted", "[player]", "Whether the player has tilted."},
        {"extraBalls", "[player]", "The player's extra balls."},
        {"credits", "", "The credits."},
        {"ballsInTrough", "", "Balls in the trough."},
        {"ballsInPlay", "", "Balls in play."},
        {"matchDigits", "", "The match digits."},
        {"addScore", "points [, player]", "Adds points; ignored while tilted or out of play."},
        {"setScore", "points [, player]", "Sets the score."},
        {"gi", "[level [, string]]", "Sets the GI level 0-8, of all strings or of one."},
        {"fastFlip", "coil, enabled", "Switches the board-local fast flip of a flipper.", A::Coil},
        {"fastFlipEnabled", "coil", "Whether the flipper's fast flip is on.", A::Coil},
        {"awardExtraBall", "[player]", "Awards an extra ball."},
        {"addCredits", "credits", "Adds credits."},
        {"knock", "", "Fires the knocker."},
        {"startGame", "", "Starts a game."},
        {"addPlayer", "", "Adds a player."},
        {"tilt", "", "Tilts the ball."},
        {"slamTilt", "", "Slam tilts the game."},
        {"endBall", "", "Ends the ball."},
        {"endGame", "", "Ends the game."},
        {"serveBall", "", "Serves a ball."},
        {"bonusDone", "", "Ends the bonus count; onBonusCount must reach it."},
        {"get", "name [, player]", "A game variable."},
        {"set", "name, value [, player]", "Sets a game variable."},
        {"add", "name, amount [, player]", "Adds to a game variable."},
        {"getBall", "name", "A variable of the ball, cleared at each ball start."},
        {"setBall", "name, value", "Sets a variable of the ball."},
        {"addBall", "name, amount", "Adds to a variable of the ball."},
        {"coil", "name", "The coil's number from emGame.names, 0 when unknown."},
        {"switch", "name", "The switch's number from emGame.names, 0 when unknown."},
        {"lamp", "name", "The lamp's number from emGame.names, 0 when unknown."},
    };
    for (LuaFunction function : game) {
        function.name = "ppuc.game." + function.name;
        function.scriptEngineOnly = true;
        functions.push_back(std::move(function));
    }

    const std::vector<LuaFunction> dmd = {
        {"width", "", "The display's width in pixels."},
        {"height", "", "The display's height in pixels."},
        {"color", "r, g, b", "Sets the drawing color."},
        {"clear", "[level]", "Clears the display."},
        {"pixel", "x, y, level", "Sets a pixel."},
        {"line", "x1, y1, x2, y2, level", "Draws a line."},
        {"rect", "x, y, w, h, level [, filled]", "Draws a rectangle."},
        {"fill", "level", "Fills the display."},
        {"text", "x, y, s [, opts]", "Draws text; opts: level, scale, align, spacing."},
        {"number", "x, y, v [, opts]", "Draws a number; opts: commas, digits, pad, ..."},
        {"textWidth", "s [, opts]", "The text's width in pixels, for aligning it."},
        {"formatNumber", "v [, opts]", "The number as text, formatted as number() draws it."},
    };
    for (LuaFunction function : dmd) {
        function.name = "ppuc.dmd." + function.name;
        function.scriptEngineOnly = true;
        functions.push_back(std::move(function));
    }
    return functions;
}

std::vector<LuaHandler> makeHandlers()
{
    return {
        {"ppuc.onSwitchChanged", "number, state", "A switch opened or closed."},
        {"ppuc.onLampChanged", "number, state", "A lamp went on or off."},
        {"ppuc.onCoilChanged", "number, state", "A coil went on or off."},
        {"ppuc.onBallChanged", "ball", "The ball in play changed."},
        {"ppuc.onPlayerChanged", "player", "The player up changed."},
        {"ppuc.onRulesUpdate", "", "Called regularly, for rules that poll."},
        {"ppuc.onAttractStart", "", "Attract mode began (ROM-less games)."},
        {"ppuc.onAttractEnd", "", "Attract mode ended (ROM-less games)."},
        {"ppuc.onGameStart", "players", "A game started (ROM-less games)."},
        {"ppuc.onPlayerAdded", "player", "A player was added (ROM-less games)."},
        {"ppuc.onStartRejected", "reason", "A start was refused: \"noCredits\", \"tooLate\", ..."},
        {"ppuc.onBallStart", "player, ball", "A ball starts (ROM-less games)."},
        {"ppuc.onBallServed", "player, ball", "The ball left the trough (ROM-less games)."},
        {"ppuc.onBallServeFailed", "attempts", "Serving the ball failed (ROM-less games)."},
        {"ppuc.onBallStuck", "player, ball", "The ball search found no ball moving."},
        {"ppuc.onBallEnd", "player, ball", "The ball drained (ROM-less games)."},
        {"ppuc.onBonusCount", "player, ball", "Count the bonus; must reach ppuc.game.bonusDone()."},
        {"ppuc.onExtraBall", "player", "An extra ball was awarded."},
        {"ppuc.onScore", "player, points, total", "Points were scored."},
        {"ppuc.onTiltWarning", "player, used, remaining", "A tilt warning (both engines)."},
        {"ppuc.onTilt", "player, ball", "The ball tilted."},
        {"ppuc.onSlamTilt", "", "The game slam tilted."},
        {"ppuc.onReplay", "player, threshold", "A replay score was reached."},
        {"ppuc.onMatch", "digits, matchedMask", "The match at the end of the game."},
        {"ppuc.onGameEnd", "players, highPlayer, highScore", "The game ended."},
        {"ppuc.onCreditsChanged", "credits", "The credits changed."},
        {"ppuc.onBallSaved", "player, count", "A ball save returned the ball (both engines)."},
        {"ppuc.onDmdFrame", "", "Draw on the display with ppuc.dmd.* (up to ~30 times a second)."},
        {"ppuc.onAdjustmentChanged", "name, value", "An operator changed an adjustment."},
        {"ppuc.canStartGame", "", "Whether a game may start; absent means allow.", true},
        {"ppuc.canAddPlayer", "nextPlayer", "Whether a player may be added; absent means allow.",
         true},
    };
}

} // namespace

const std::vector<LuaFunction>& luaFunctions()
{
    static const std::vector<LuaFunction> functions = makeFunctions();
    return functions;
}

const std::vector<LuaHandler>& luaHandlers()
{
    static const std::vector<LuaHandler> handlers = makeHandlers();
    return handlers;
}

const LuaFunction* findLuaFunction(std::string_view name)
{
    for (const LuaFunction& function : luaFunctions()) {
        if (function.name == name) {
            return &function;
        }
    }
    return nullptr;
}

const LuaHandler* findLuaHandler(std::string_view name)
{
    for (const LuaHandler& handler : luaHandlers()) {
        if (handler.name == name) {
            return &handler;
        }
    }
    return nullptr;
}

bool isLuaApiTable(std::string_view name)
{
    return name == "ppuc" || name == "ppuc.game" || name == "ppuc.dmd";
}

std::string handlerTemplate(const LuaHandler& handler)
{
    std::string text = "function " + handler.name + "(" + handler.parameters + ")\n";
    text += handler.query ? "  return true\n" : "  \n";
    text += "end\n";
    return text;
}

const std::vector<std::string>& luaKeywords()
{
    static const std::vector<std::string> keywords = {
        "and", "break", "do", "else", "elseif", "end", "false", "for", "function", "global",
        "goto", "if", "in", "local", "nil", "not", "or", "repeat", "return", "then", "true",
        "until", "while",
    };
    return keywords;
}

const std::vector<std::string>& luaLibraryNames()
{
    static const std::vector<std::string> names = {
        "assert", "error", "ipairs", "next", "pairs", "pcall", "print", "rawequal", "rawget",
        "rawlen", "rawset", "select", "setmetatable", "getmetatable", "tonumber", "tostring",
        "type", "xpcall", "math", "string", "table",
    };
    return names;
}

} // namespace ppucconfig::model
