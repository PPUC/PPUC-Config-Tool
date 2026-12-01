#pragma once

#include <QString>

#include <functional>
#include <optional>
#include <vector>

#include "model/Game.h"
#include "model/Schema.h"
#include "value/Value.h"

class QWidget;

namespace ppucconfig::app {

// Receives a field's new value as the user makes it; nothing removes the key.
using SetValue = std::function<void(std::optional<value::Value>)>;

// The widget that edits a field, built from its spec, as the form and the tables show it:
// numbers in spin boxes, flags as check boxes, choices and references as lists, a device's port
// as its board's connectors, a color with a picker.
[[nodiscard]] QWidget* createFieldWidget(const model::Game& game, const model::FieldSpec& spec,
                                         const model::Component& component,
                                         const value::Value* value, QWidget* parent, SetValue set);

// The components a reference may name, by number.
[[nodiscard]] std::vector<const model::Component*> targetsOf(const model::Game& game,
                                                             const model::FieldSpec& spec);
// "1, 2, 3" as a list of numbers; nothing when the text is empty or not numbers.
[[nodiscard]] std::optional<value::Value> integerList(const QString& text);
[[nodiscard]] QString integerListText(const value::Value* value);
// A reference (an ID, or a number nothing in the project has) as the number of what it names.
[[nodiscard]] QString referenceNumber(const model::Game& game, const value::Value& reference);
// A number as the ID of the one switch (switch or matrix switch) or output that has it; the
// number itself when none or several have it.
[[nodiscard]] value::Value referenceOf(const model::Game& game, int64_t number,
                                      model::ComponentKind target);
// A field's value as a table shows it: a reference by its component's label, a port by the
// connector's label, a list by its numbers.
[[nodiscard]] QString fieldText(const model::Game& game, const model::FieldSpec& spec,
                                const model::Component& component, const value::Value* value);

} // namespace ppucconfig::app
