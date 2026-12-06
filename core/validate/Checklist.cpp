#include "validate/Checklist.h"

#include "model/Schema.h"
#include "runtime/Variants.h"

namespace ppucconfig::validate {

using model::Component;
using model::ComponentKind;
using model::Game;

namespace {

Step stepOfComponent(const Component* component)
{
    if (!component) {
        return Step::Machine;
    }
    switch (component->kind) {
    case ComponentKind::Game:
    case ComponentKind::Board:
    case ComponentKind::Slide:
        return Step::Machine;
    case ComponentKind::Variant:
    case ComponentKind::Rule:
    case ComponentKind::DipSwitch:
        return Step::Games;
    default:
        return Step::Wiring;
    }
}

bool enabled(const Component& component, std::string_view path)
{
    const value::Value* value = model::fieldAt(component.fields, path);
    return value && value->toBool().value_or(false);
}

} // namespace

Step stepOf(const Game& game, const Issue& issue)
{
    return stepOfComponent(issue.componentId.empty() ? nullptr : game.find(issue.componentId));
}

std::vector<ChecklistStep> checklist(const Game& game, const std::vector<Issue>& issues)
{
    std::vector<ChecklistStep> steps(4);
    steps[0].step = Step::Machine;
    steps[1].step = Step::Wiring;
    steps[2].step = Step::Games;
    steps[3].step = Step::TestRun;
    ChecklistStep& machine = steps[0];
    ChecklistStep& wiring = steps[1];
    ChecklistStep& games = steps[2];

    machine.count = static_cast<int>(game.ofKind(ComponentKind::Board).size());
    const value::Value* platform = model::fieldAt(game.game().fields, "ioBoards.platform");
    if (!platform || !platform->isScalar() || platform->text().empty()) {
        machine.missing.push_back(Missing::Platform);
    }
    if (machine.count == 0) {
        machine.missing.push_back(Missing::Boards);
    }

    const int switches = static_cast<int>(game.ofKind(ComponentKind::Switch).size() +
                                          game.ofKind(ComponentKind::MatrixSwitch).size());
    const int outputs = static_cast<int>(game.ofKind(ComponentKind::Output).size());
    wiring.count = switches + outputs + static_cast<int>(game.ofKind(ComponentKind::Led).size() +
                                                         game.ofKind(ComponentKind::MatrixLamp).size());
    if (switches == 0) {
        wiring.missing.push_back(Missing::Switches);
    }
    if (outputs == 0) {
        wiring.missing.push_back(Missing::Outputs);
    }

    const std::vector<const Component*> variants = runtime::variants(game);
    games.count = static_cast<int>(variants.size());
    if (variants.empty()) {
        games.missing.push_back(Missing::Variants);
    }
    for (const Component* variant : variants) {
        if (!game.isActive(*variant)) {
            continue;
        }
        if (runtime::variantEngine(*variant) == "script") {
            if (!enabled(*variant, "gameYaml.emGame.enabled")) {
                games.missing.push_back(Missing::GameFlow);
                if (games.target.empty()) {
                    games.target = variant->id;
                }
            }
        } else if (runtime::variantRom(*variant).empty()) {
            games.missing.push_back(Missing::Rom);
            if (games.target.empty()) {
                games.target = variant->id;
            }
        }
    }
    if (games.target.empty() && !variants.empty()) {
        games.target = variants.front()->id;
    }

    // The issues, by the step of their component; the first error's (else warning's)
    // component is where the step leads.
    std::vector<std::string> firstWarning(steps.size());
    std::vector<bool> errorTarget(steps.size(), false);
    for (const Issue& issue : issues) {
        const Component* component =
            issue.componentId.empty() ? nullptr : game.find(issue.componentId);
        const auto index = static_cast<std::size_t>(stepOfComponent(component));
        ChecklistStep& step = steps[index];
        const std::string where = component ? component->id : game.game().id;
        if (issue.severity == Severity::Error) {
            ++step.errors;
            if (!errorTarget[index]) {
                step.target = where;
                errorTarget[index] = true;
            }
        } else {
            ++step.warnings;
            if (firstWarning[index].empty()) {
                firstWarning[index] = where;
            }
        }
    }
    for (std::size_t index = 0; index < 3; ++index) {
        if (!errorTarget[index] && !firstWarning[index].empty() && steps[index].missing.empty()) {
            steps[index].target = firstWarning[index];
        }
    }
    if (wiring.target.empty()) {
        const std::vector<const Component*> boards = game.ofKind(ComponentKind::Board);
        if (!boards.empty()) {
            wiring.target = boards.front()->id;
        }
    }
    return steps;
}

} // namespace ppucconfig::validate
