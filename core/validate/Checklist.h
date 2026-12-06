#pragma once

#include <string>
#include <vector>

#include "model/Game.h"
#include "validate/Validation.h"

namespace ppucconfig::validate {

// A project's way to a game that runs, step by step, as its start page shows it: what each step
// lacks and the issues the checks found there. The window words it.

enum class Step {
    // The platform, the boards (the machine's own fields, its settings, the boards, the slides).
    Machine,
    // The switches, outputs, LEDs and matrices on the boards, and their effects.
    Wiring,
    // The variants: their ROM or game flow, their rules and DIP switches.
    Games,
    // Playing it: on the desk, on the boards or in VPX. Nothing to check; always open.
    TestRun,
};

// What a step still lacks.
enum class Missing {
    Platform,
    Boards,
    Switches,
    Outputs,
    Variants,
    // An original ROM's variant without its ROM.
    Rom,
    // A custom game whose game flow (game.yaml's emGame) is not enabled.
    GameFlow,
};

struct ChecklistStep {
    Step step = Step::Machine;
    // Boards, devices or variants, by the step.
    int count = 0;
    int errors = 0;
    int warnings = 0;
    std::vector<Missing> missing;
    // Where to go: the component of the first error, else of the first warning, else the
    // step's own place (empty: the machine).
    std::string target;
    // Nothing missing, no errors.
    [[nodiscard]] bool done() const { return missing.empty() && errors == 0; }
};

// The step an issue counts in: the step of its component.
[[nodiscard]] Step stepOf(const model::Game& game, const Issue& issue);

[[nodiscard]] std::vector<ChecklistStep> checklist(const model::Game& game,
                                                   const std::vector<Issue>& issues);

} // namespace ppucconfig::validate
