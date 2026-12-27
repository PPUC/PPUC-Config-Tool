#include "TestSupport.h"

#include <algorithm>
#include <chrono>

#include "io/Yaml.h"
#include "project/ProjectFile.h"
#include "runtime/Variants.h"
#include "sim/RulesPreview.h"

using namespace ppucconfig;
using test::expect;

namespace {

// As much of a kit as the preview looks at.
constexpr const char* kKit = R"(
kit = {modes = {}, shots = {}}
local all, on, defs = {}, {}, {}
function kit.shots.define(name, def) defs[name] = def end
function kit.mode(def) all[def.name] = def; def.config = def.config or {}; return def end
function kit.modes.start(name)
  local m = all[name]
  if m.refuse then return end
  on[name] = true
  for _, n in ipairs(m.lights or {}) do ppuc.blinkLamp(n, 100, 300) end
  if m.color then for _, n in ipairs(m.lights or {}) do ppuc.setLampColor(n, m.color) end end
end
function kit.modes.running(name) return on[name] == true end
function kit.modes.list()
  local out = {}
  for name in pairs(on) do out[#out + 1] = name end
  return out
end
function kit.modes.lampClaims(n)
  for name in pairs(on) do
    for _, l in ipairs(all[name].lights or {}) do
      if l == n then return {{mode = all[name]}} end
    end
  end
  return {}
end
kit.mode{name = "of_the_kit"}
)";

constexpr const char* kRules = R"(kit.shots.define("ramp", {switches = {21}, after = 22, lamps = {5}})
kit.mode{name = "river", group = "shell", priority = 100, color = "FF3000", lights = {5, 6},
  config = {time = 30, shots = {"ramp"}, draw = function() end},
  tutorial = {title = {en = "River", de = "Fluss"}, text = "Shoot the ramp"},
  shotHandlers = {ramp = function() end}, switchHandlers = {[33] = function() end}}
kit.mode{name = "later", refuse = true}
function ppuc.onGameStart() ppuc.setLamp(9, 1) end
)";

std::vector<sim::RulesFile> files(const std::string& rules)
{
    return {{"0100-kit.lua", kKit, {}, true}, {"0600-river.lua", rules, "rule-1", false}};
}

void testModesAndLamps()
{
    const model::Game game;
    sim::RulesPreview preview(files(kRules), game, "de");
    expect(preview.problems().empty(),
           "the rules load: " + (preview.problems().empty() ? "" : preview.problems().front()));
    expect(preview.usesKit() && preview.modes().size() == 2 && !preview.mode("of_the_kit"),
           "the rules' modes, not the kit's own");
    const sim::RulesMode* river = preview.mode("river");
    expect(river && river->title == "Fluss" && river->text == "Shoot the ramp" &&
               river->group == "shell" && river->priority == 100 &&
               river->colors == std::vector<std::string>{"FF3000"},
           "a mode's texts in the wanted language, its group, priority and color");
    expect(river->shots == std::vector<std::string>{"ramp"} && river->switches == std::vector<int>{33},
           "what it listens to");
    expect(river->config.size() == 2 && river->config[0].first == "shots" &&
               river->config[0].second == "ramp" && river->config[1].second == "30",
           "its plain settings, no functions");
    expect(river->place.ruleId == "rule-1" && river->place.line >= 2 && river->place.line <= 5,
           "where it is defined");
    const sim::RulesShot* ramp = preview.shot("ramp");
    expect(ramp && ramp->switches == std::vector<int>{21} && ramp->after == std::vector<int>{22} &&
               ramp->lamps == std::vector<int>{5} && ramp->place.line == 1,
           "a shot's switches and lamps");

    preview.startGame();
    preview.advance(1000);
    expect(preview.startMode("river") && preview.running("river"), "the mode starts");
    expect(!preview.startMode("later"), "a mode that refuses does not run");
    const sim::RulesSnapshot now = preview.snapshot("river");
    expect(now.now == 1000 && now.inGame && now.running == std::vector<std::string>{"river"},
           "virtual time and what runs");
    expect(now.lamps.size() == 3, "three lamps");
    const auto lamp = [&](int number) {
        return *std::find_if(now.lamps.begin(), now.lamps.end(),
                             [&](const sim::RulesLamp& l) { return l.number == number; });
    };
    expect(lamp(5).own && lamp(5).onMs == 100 && lamp(5).offMs == 300 && lamp(5).color == "FF3000",
           "the mode's lamp blinks in its color");
    expect(!lamp(9).own && lamp(9).onMs == 0, "the game's lamp is steady and not the mode's");
}

void testProblems()
{
    const model::Game game;
    sim::RulesPreview syntax(files("local = 1\n"), game);
    expect(syntax.problems().size() == 1 && syntax.placeOf(syntax.problems()[0]).ruleId == "rule-1" &&
               syntax.placeOf(syntax.problems()[0]).line == 1,
           "a syntax error names its rule and line");

    // What a rule must not reach.
    sim::RulesPreview closed(files("assert(not io and not os and not require and not load)\n"), game);
    expect(closed.problems().empty(), "no files and no programs");

    const auto began = std::chrono::steady_clock::now();
    sim::RulesPreview endless(
        files("function ppuc.onGameStart() while true do pcall(function() while true do end end) end end\n"),
        game);
    endless.startGame();
    (void)endless.snapshot();
    expect(!endless.problems().empty(), "an endless rule is a problem");
    expect(std::chrono::steady_clock::now() - began < std::chrono::seconds(10), "and ends");

    sim::RulesPreview greedy(files("local t = {} for i = 1, 1e9 do t[i] = ('x'):rep(1000) .. i end\n"),
                             game);
    expect(!greedy.problems().empty(), "a rule that takes all memory is a problem");

    sim::RulesPreview plain({{"0010-a.lua", "function ppuc.onGameStart() ppuc.setLamp(3, 1) end\n", "a"}},
                            game);
    plain.startGame();
    expect(!plain.usesKit() && plain.modes().empty() && plain.snapshot().lamps.size() == 1,
           "rules without the kit light their lamps");
}

// The simulator is ppuc's; the real kit and a real game, where they are beside this repository.
void testStack()
{
    const std::filesystem::path stack = PPUC_CONFIG_STACK_DIR;
    const auto theirs = io::readTextFile(stack / "ppuc/lua/sim.lua");
    if (!theirs) {
        std::cout << "skipped: the rules preview with ppuc's kit (no ppuc beside this repository)\n";
        return;
    }
    expect(theirs == io::readTextFile(std::filesystem::path(PPUC_CONFIG_SOURCE_DIR) /
                                      "libs/ppuc-lua/sim.lua"),
           "libs/ppuc-lua/sim.lua is ppuc's (libs/ppuc-lua/README.md)");
    const std::filesystem::path project = stack / "PPUC_Game_Dirty_Harry/Dirty_Harry";
    if (!std::filesystem::exists(project)) {
        std::cout << "skipped: the rules preview with Dirty Harry\n";
        return;
    }
    const project::OpenResult opened = project::openProject(project);
    expect(opened.game.has_value(), "Dirty Harry opens");
    for (const model::Component* variant : runtime::variants(*opened.game)) {
        if (runtime::variantEngine(*variant) != "script") {
            continue;
        }
        const model::Game resolved = runtime::resolveVariant(*opened.game, variant->id);
        sim::RulesPreview preview(sim::rulesFiles(resolved, stack / "ppuc/lua/kit"), resolved);
        for (const std::string& problem : preview.problems()) {
            std::cout << "Dirty Harry: " << problem << '\n';
        }
        expect(preview.problems().empty(), "its rules load");
        expect(preview.modes().size() > 20 && preview.shots().size() > 10, "its modes and shots");
        std::size_t started = 0;
        const auto began = std::chrono::steady_clock::now();
        for (const sim::RulesMode& mode : preview.modes()) {
            sim::RulesPreview run(sim::rulesFiles(resolved, stack / "ppuc/lua/kit"), resolved);
            run.startGame();
            run.advance(1500);
            const bool runs = run.startMode(mode.name);
            run.advance(1500);
            const sim::RulesSnapshot now = run.snapshot(mode.name);
            const auto own = std::count_if(now.lamps.begin(), now.lamps.end(),
                                           [](const sim::RulesLamp& lamp) { return lamp.own; });
            started += runs && own > 0 ? 1U : 0U;
            for (const std::string& problem : run.problems()) {
                std::cout << "Dirty Harry, " << mode.name << ": " << problem << '\n';
            }
        }
        std::cout << "Dirty Harry: " << preview.modes().size() << " modes, " << preview.shots().size()
                  << " shots, " << started << " modes light lamps of their own, "
                  << std::chrono::duration_cast<std::chrono::milliseconds>(
                         std::chrono::steady_clock::now() - began).count()
                  << " ms\n";
        expect(started > 10, "most modes light their lamps");
    }
}

} // namespace

void runRulesPreviewTests()
{
    testModesAndLamps();
    testProblems();
    testStack();
}
