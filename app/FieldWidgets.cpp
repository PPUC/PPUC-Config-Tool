#include "FieldWidgets.h"

#include <map>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSpinBox>

#include <algorithm>
#include <map>

#include "ColorEdit.h"
#include "ComponentEditor.h"
#include "model/BoardHardware.h"
#include "model/BoardTypes.h"
#include "model/Lamps.h"
#include "model/Platforms.h"

namespace ppucconfig::app {

using model::Component;
using model::ComponentKind;
using model::FieldSpec;
using model::FieldType;
using value::Value;

namespace {

// A choice as the form shows it: the project's own fields in words, the runtime files' values as
// they are written.
QString choiceLabel(const std::string& key, std::string_view choice)
{
    static const std::map<std::pair<std::string_view, std::string_view>, const char*> labels = {
        {{"mount", "playfield"}, QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Under the playfield")},
        {{"mount", "cabinet"}, QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Cabinet bottom")},
        {{"mount", "backbox"}, QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Backbox")},
        {{"rs485.master", "cpu"}, QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "PPUC/CPU")},
        {{"rs485.master", "usb"}, QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "USB-RS485 adapter")},
        {{"rs485.masterMount", "playfield"}, QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Under the playfield")},
        {{"rs485.masterMount", "cabinet"}, QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Cabinet bottom")},
        {{"rs485.masterMount", "backbox"}, QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Backbox")},
        {{"rs485.masterMount", "outside"}, QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Outside the machine (at a PC)")},
        {{"columns", "hi1"}, QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "From Hi_1 (connector 11) to Hi_8")},
        {{"columns", "hi8"}, QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "From Hi_8 (connector 18) to Hi_1")},
        {{"rs485.adapterResistors", "none"}, QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "None")},
        {{"rs485.adapterResistors", "termination"}, QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Termination (120 Ohm)")},
        {{"rs485.adapterResistors", "bias"}, QT_TRANSLATE_NOOP("ppucconfig::app::ComponentEditor", "Bias")},
    };
    const auto it = labels.find({key, choice});
    return it == labels.end() ? QString::fromUtf8(choice.data(), static_cast<qsizetype>(choice.size()))
                              : QCoreApplication::translate("ppucconfig::app::ComponentEditor", it->second);
}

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

const Component* boardOf(const model::Game& game, const Component& component)
{
    const Value* board = component.fields.find("board");
    return board && board->isString() ? game.find(board->text()) : nullptr;
}

model::DeviceUse useOf(const FieldSpec& spec, const Component& component)
{
    if (spec.use == model::DeviceUse::Output &&
        (model::textField(component.fields, "type") == "lamp" || model::isGiOutput(component))) {
        return model::DeviceUse::Lamp;
    }
    return spec.use;
}

} // namespace

std::vector<const Component*> targetsOf(const model::Game& game, const FieldSpec& spec)
{
    std::vector<const Component*> targets = game.ofKind(spec.target);
    if (spec.matrixSwitches) {
        const std::vector<const Component*> matrix = game.ofKind(ComponentKind::MatrixSwitch);
        targets.insert(targets.end(), matrix.begin(), matrix.end());
    }
    std::stable_sort(targets.begin(), targets.end(), [](const Component* a, const Component* b) {
        return model::intField(a->fields, "number") < model::intField(b->fields, "number");
    });
    return targets;
}

std::optional<Value> integerList(const QString& text)
{
    Value list = Value::list();
    for (const QString& part : text.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        bool ok = false;
        const qlonglong number = part.trimmed().toLongLong(&ok);
        if (!ok) {
            return std::nullopt;
        }
        list.push(Value::integer(number));
    }
    return list;
}

QString integerListText(const Value* value)
{
    QStringList parts;
    if (value && value->isList()) {
        for (const Value& item : value->items()) {
            parts << fromUtf8(item.text());
        }
    }
    return parts.join(QStringLiteral(", "));
}

QString referenceNumber(const model::Game& game, const Value& reference)
{
    if (reference.isString()) {
        const Component* target = game.find(reference.text());
        return target ? QString::number(model::intField(target->fields, "number"))
                      : QStringLiteral("?");
    }
    return fromUtf8(reference.text());
}

Value referenceOf(const model::Game& game, int64_t number, ComponentKind target)
{
    std::vector<const Component*> candidates = game.ofKind(target);
    if (target == ComponentKind::Switch) {
        const std::vector<const Component*> matrix = game.ofKind(ComponentKind::MatrixSwitch);
        candidates.insert(candidates.end(), matrix.begin(), matrix.end());
    }
    const Component* found = nullptr;
    const int64_t wanted =
        target == ComponentKind::Switch ? model::busSwitchNumber(number) : number;
    for (const Component* candidate : candidates) {
        if (model::runtimeNumber(*candidate) == wanted) {
            if (found) {
                return Value::integer(number);
            }
            found = candidate;
        }
    }
    return found ? Value::string(found->id) : Value::integer(number);
}

QString fieldText(const model::Game& game, const FieldSpec& spec, const Component& component,
                  const Value* value)
{
    if (!value || value->isNull()) {
        return {};
    }
    switch (spec.type) {
    case FieldType::Reference: {
        const Component* target = value->isString() ? game.find(value->text()) : nullptr;
        if (model::isOnCpu(game, component) && target == &game.game()) {
            return fromView(model::kCpuTypeName);
        }
        if (target) {
            return ComponentEditor::componentLabel(*target);
        }
        return value->toInteger().value_or(0) == 0 ? QString()
                                                   : ComponentEditor::tr("Number %1").arg(fromUtf8(value->text()));
    }
    case FieldType::ReferenceList: {
        QStringList names;
        for (const Value& item : value->isList() ? value->items() : std::vector<Value>()) {
            const Component* target = item.isString() ? game.find(item.text()) : nullptr;
            names << (target ? fromUtf8(model::textField(target->fields, "number"))
                             : fromUtf8(item.text()));
        }
        return names.join(QStringLiteral(", "));
    }
    case FieldType::IntegerList:
        return integerListText(value);
    case FieldType::ColorList: {
        QStringList colors;
        for (const Value& item : value->isList() ? value->items() : std::vector<Value>()) {
            colors << fromUtf8(item.text());
        }
        return colors.join(QStringLiteral(", "));
    }
    case FieldType::RangeList: {
        QStringList ranges;
        for (const Value& range : value->isList() ? value->items() : std::vector<Value>()) {
            // LED positions, counted from 1 for people (FieldSpec::oneBased).
            ranges << QStringLiteral("%1: %2-%3")
                          .arg(model::intField(range, "number"))
                          .arg(model::intField(range, "from") + 1)
                          .arg(model::intField(range, "to") + 1);
        }
        return ranges.join(QStringLiteral(", "));
    }
    case FieldType::Integer:
        if (spec.percent && value->toInteger()) {
            return QStringLiteral("%1 %").arg(model::byteToPercent(*value->toInteger()));
        }
        if (spec.oneBased && value->toInteger()) {
            return QString::number(*value->toInteger() + 1);
        }
        for (const auto& [number, name] : spec.named) {
            if (value->toInteger() == number) {
                return fromView(name);
            }
        }
        return value->isScalar() ? fromUtf8(value->text()) : QString();
    case FieldType::TextList: {
        QStringList words;
        for (const Value& item : value->isList() ? value->items() : std::vector<Value>()) {
            words << fromUtf8(item.text());
        }
        return words.join(QStringLiteral(", "));
    }
    case FieldType::LongText: {
        const QString text = value->isScalar() ? fromUtf8(value->text()) : QString();
        const qsizetype newline = text.indexOf(QLatin1Char('\n'));
        return newline < 0 ? text : text.left(newline) + QStringLiteral(" ...");
    }
    case FieldType::Port: {
        const Component* board = boardOf(game, component);
        return fromUtf8(model::portLabel(board ? model::pinTypeName(*board) : std::string(),
                                         static_cast<int>(value->toInteger().value_or(-1))));
    }
    default:
        if (value->isMap() && value->find("x") && value->find("y")) {
            return QStringLiteral("%1, %2").arg(fromUtf8(model::textField(*value, "x")),
                                                fromUtf8(model::textField(*value, "y")));
        }
        if (value->isList()) {
            return QString::number(value->items().size());
        }
        return value->isScalar() ? fromUtf8(value->text()) : QString();
    }
}

QWidget* createFieldWidget(const model::Game& game, const FieldSpec& spec,
                           const Component& component, const Value* value, QWidget* parent,
                           SetValue set)
{
    const std::string key(spec.key);
    QWidget* widget = nullptr;
    switch (spec.type) {
    case FieldType::Integer: {
        if (!spec.named.empty()) {
            // Offered by name, written as the number.
            auto* box = new QComboBox(parent);
            if (spec.optional || !value) {
                box->addItem(ComponentEditor::tr("(not set)"), QVariant());
            }
            for (const auto& [number, name] : spec.named) {
                box->addItem(QStringLiteral("%1 (%2)").arg(fromView(name)).arg(number),
                             static_cast<qlonglong>(number));
            }
            const std::optional<int64_t> current = value ? value->toInteger() : std::nullopt;
            if (current && box->findData(static_cast<qlonglong>(*current)) < 0) {
                box->addItem(QString::number(*current), static_cast<qlonglong>(*current));
            }
            box->setCurrentIndex(std::max(
                0, current ? box->findData(static_cast<qlonglong>(*current)) : 0));
            QObject::connect(box, &QComboBox::currentIndexChanged, box, [set, box](int) {
                const QVariant data = box->currentData();
                set(data.isValid() ? std::optional<Value>(Value::integer(data.toLongLong()))
                                   : std::nullopt);
            });
            widget = box;
            break;
        }
        if (spec.percent) {
            // 0 to 100 %, written as 0 to 255; what is not touched keeps its byte.
            auto* box = new QSpinBox(parent);
            box->setRange(0, 100);
            box->setSuffix(QStringLiteral(" %"));
            const std::optional<int64_t> current = value ? value->toInteger() : std::nullopt;
            if (current) {
                box->setValue(model::byteToPercent(*current));
            } else {
                box->setSpecialValueText(ComponentEditor::tr("(not set)"));
                box->setMinimum(-1);
                box->setValue(-1);
            }
            box->setToolTip(ComponentEditor::tr("0 to 100 %, written as 0 to 255"));
            QObject::connect(box, &QSpinBox::valueChanged, box, [set](int percent) {
                if (percent < 0) {
                    set(std::nullopt);
                } else {
                    set(Value::integer(model::percentToByte(percent)));
                }
            });
            widget = box;
            break;
        }
        // A position counted from 1 is shown one higher and kept as it is written (from 0).
        const int shift = spec.oneBased ? 1 : 0;
        auto* box = new QSpinBox(parent);
        box->setRange(static_cast<int>(spec.min) + shift, static_cast<int>(spec.max) + shift);
        box->setValue(value ? static_cast<int>(value->toInteger().value_or(0)) + shift : shift);
        if (!value) {
            box->setSpecialValueText(ComponentEditor::tr("(not set)"));
            box->setMinimum(static_cast<int>(spec.min) + shift - 1);
            box->setValue(box->minimum());
        }
        if (spec.oneBased) {
            box->setToolTip(ComponentEditor::tr("Counted from 1; io-boards.yaml counts from 0"));
        }
        if (model::showsOtherFields(component.kind, spec.key)) {
            // The edit builds the form again: with the whole number, not after its first digit.
            box->setKeyboardTracking(false);
        }
        QObject::connect(box, &QSpinBox::valueChanged, box, [set, spec, shift](int number) {
            if (number - shift < spec.min) {
                set(std::nullopt);
            } else {
                set(Value::integer(number - shift));
            }
        });
        widget = box;
        break;
    }
    case FieldType::Color: {
        auto* edit = new ColorEdit(parent);
        edit->setColor(value && value->isScalar() ? fromUtf8(value->text()) : QString());
        QObject::connect(edit, &ColorEdit::colorEdited, edit, [set](const QString& text) {
            set(Value::string(toUtf8(text)));
        });
        widget = edit;
        break;
    }
    case FieldType::ColorList: {
        // Up to three colors; an empty one is left out.
        auto* box = new QWidget(parent);
        auto* layout = new QHBoxLayout(box);
        layout->setContentsMargins(0, 0, 0, 0);
        std::vector<ColorEdit*> edits;
        for (int i = 0; i < 3; ++i) {
            auto* edit = new ColorEdit(box);
            edit->setObjectName(QStringLiteral("color%1").arg(i + 1));
            if (value && value->isList() && i < static_cast<int>(value->items().size())) {
                edit->setColor(fromUtf8(value->items()[static_cast<std::size_t>(i)].text()));
            }
            layout->addWidget(edit);
            edits.push_back(edit);
        }
        for (ColorEdit* edit : edits) {
            QObject::connect(edit, &ColorEdit::colorEdited, box, [set, edits](const QString&) {
                Value list = Value::list();
                for (const ColorEdit* other : edits) {
                    if (ColorEdit::toColor(other->color()).isValid()) {
                        list.push(Value::string(toUtf8(other->color())));
                    }
                }
                set(std::move(list));
            });
        }
        widget = box;
        break;
    }
    case FieldType::RangeList: {
        auto* line = new QLineEdit(parent);
        QStringList ranges;
        if (value && value->isList()) {
            for (const Value& range : value->items()) {
                ranges << QStringLiteral("%1: %2-%3")
                              .arg(model::intField(range, "number"))
                              .arg(model::intField(range, "from") + 1)
                              .arg(model::intField(range, "to") + 1);
            }
        }
        line->setText(ranges.join(QStringLiteral(", ")));
        // The LEDs counted from 1, written to io-boards.yaml from 0.
        line->setPlaceholderText(
            ComponentEditor::tr("number: first-last LED, counted from 1, as 1: 1-10, 2: 11-20"));
        QObject::connect(line, &QLineEdit::textEdited, line, [set](const QString& text) {
            Value list = Value::list();
            int64_t number = 1;
            for (QString part : text.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                // "1: 13-31", or "13-31" for the next number.
                const qsizetype colon = part.indexOf(QLatin1Char(':'));
                if (colon >= 0) {
                    bool numberOk = false;
                    number = part.left(colon).trimmed().toLongLong(&numberOk);
                    if (!numberOk) {
                        return;
                    }
                    part = part.mid(colon + 1);
                }
                const QStringList ends = part.trimmed().split(QLatin1Char('-'));
                bool fromOk = false;
                bool toOk = false;
                const qlonglong from = ends.value(0).trimmed().toLongLong(&fromOk);
                const qlonglong to = ends.value(1).trimmed().toLongLong(&toOk);
                if (ends.size() != 2 || !fromOk || !toOk || from < 1 || to < from) {
                    return; // Not done typing.
                }
                Value range = Value::map();
                range.set("number", Value::integer(number++));
                range.set("from", Value::integer(from - 1));
                range.set("to", Value::integer(to - 1));
                list.push(std::move(range));
            }
            set(std::move(list));
        });
        widget = line;
        break;
    }
    case FieldType::TextList: {
        auto* line = new QLineEdit(parent);
        QStringList words;
        if (value && value->isList()) {
            for (const Value& item : value->items()) {
                words << fromUtf8(item.text());
            }
        }
        line->setText(words.join(QStringLiteral(", ")));
        line->setPlaceholderText(ComponentEditor::tr("Separated by commas"));
        QObject::connect(line, &QLineEdit::textEdited, line, [set](const QString& text) {
            Value list = Value::list();
            for (const QString& word : text.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                if (!word.trimmed().isEmpty()) {
                    list.push(Value::string(toUtf8(word.trimmed())));
                }
            }
            set(list.items().empty() ? std::nullopt : std::optional<Value>(std::move(list)));
        });
        widget = line;
        break;
    }
    case FieldType::LongText: {
        auto* text = new QPlainTextEdit(parent);
        text->setPlainText(value && value->isScalar() ? fromUtf8(value->text()) : QString());
        text->setTabChangesFocus(true);
        text->setMaximumHeight(110);
        QObject::connect(text, &QPlainTextEdit::textChanged, text, [set, text] {
            const std::string bytes = toUtf8(text->toPlainText());
            set(bytes.empty() ? std::nullopt : std::optional<Value>(Value::string(bytes)));
        });
        widget = text;
        break;
    }
    case FieldType::Decimal:
    case FieldType::Text: {
        auto* line = new QLineEdit(parent);
        line->setText(value && value->isScalar() ? fromUtf8(value->text()) : QString());
        const bool wasString = !value || value->isString() || spec.type != FieldType::Decimal;
        QObject::connect(line, &QLineEdit::textEdited, line, [set, wasString](const QString& text) {
            const std::string bytes = toUtf8(text);
            set(wasString ? Value::string(bytes) : Value::plain(bytes));
        });
        widget = line;
        break;
    }
    case FieldType::Flag:
    case FieldType::Boolean: {
        auto* box = new QCheckBox(parent);
        const bool isEnabledField = key == "enabled";
        box->setChecked(value ? value->toBool().value_or(false)
                              : (isEnabledField ? true : false));
        const bool always = spec.type == FieldType::Boolean && !isEnabledField;
        QObject::connect(box, &QCheckBox::toggled, box, [set, always, isEnabledField](bool checked) {
            if (isEnabledField) {
                // Taking part is the default and is not written.
                set(checked ? std::nullopt : std::optional<Value>(Value::boolean(false)));
            } else if (always || checked) {
                set(Value::boolean(checked));
            } else {
                set(std::nullopt);
            }
        });
        widget = box;
        break;
    }
    case FieldType::Choice: {
        auto* box = new QComboBox(parent);
        if (spec.optional) {
            box->addItem(key == "pollEvents" ? ComponentEditor::tr("Automatic") : ComponentEditor::tr("(none)"), QString());
        }
        const QString current = value && value->isScalar() ? fromUtf8(value->text()) : QString();
        for (const std::string_view choice : spec.choices) {
            box->addItem(choiceLabel(key, choice), fromView(choice));
        }
        if (!current.isEmpty() && box->findData(current) < 0) {
            // A value the tool does not offer is kept, not replaced by the first offer.
            box->addItem(ComponentEditor::tr("%1 (not known to the tool)").arg(current), current);
        }
        box->setCurrentIndex(std::max(0, box->findData(current)));
        const bool wasString = value && value->isString();
        QObject::connect(box, &QComboBox::currentIndexChanged, box, [set, box, wasString](int) {
            const QString data = box->currentData().toString();
            if (data.isEmpty()) {
                set(std::nullopt);
            } else {
                set(wasString ? Value::string(toUtf8(data)) : Value::plain(toUtf8(data)));
            }
        });
        widget = box;
        break;
    }
    case FieldType::Reference: {
        auto* box = new QComboBox(parent);
        if (spec.optional) {
            box->addItem(ComponentEditor::tr("(none)"), QString());
        }
        const std::vector<const Component*> targets = targetsOf(game, spec);
        for (const Component* target : targets) {
            box->addItem(ComponentEditor::componentLabel(*target), fromUtf8(target->id));
        }
        // An LED string may hang on the PPUC/CPU too, where that is the bus master.
        if (component.kind == ComponentKind::LedString && key == "board" &&
            (model::busMaster(game) == model::BusMaster::Cpu || model::isOnCpu(game, component))) {
            box->addItem(fromView(model::kCpuTypeName), fromUtf8(game.game().id));
        }
        QString current;
        if (value && value->isString()) {
            current = fromUtf8(value->text());
            if (box->findData(current) < 0) {
                box->addItem(ComponentEditor::tr("(not in the project)"), current);
            }
        } else if (value && value->toInteger().value_or(0) != 0) {
            // A number from a hand-written file that names nothing the project has.
            current = QStringLiteral("#") + fromUtf8(value->text());
            box->addItem(ComponentEditor::tr("Number %1 (not in the project)").arg(fromUtf8(value->text())),
                         current);
        }
        box->setCurrentIndex(std::max(0, box->findData(current)));
        const bool zeroForNone = key == "fastFlipSwitch";
        QObject::connect(box, &QComboBox::currentIndexChanged, box, [set, box, zeroForNone](int) {
            const QString data = box->currentData().toString();
            if (data.startsWith(QLatin1Char('#'))) {
                set(Value::plain(toUtf8(data.mid(1))));
            } else if (data.isEmpty()) {
                // ppuc reads an output's fastFlipSwitch always; 0 is none.
                set(zeroForNone ? std::optional<Value>(Value::integer(0)) : std::nullopt);
            } else {
                set(Value::string(toUtf8(data)));
            }
        });
        widget = box;
        break;
    }
    case FieldType::ReferenceList: {
        auto* list = new QListWidget(parent);
        const std::vector<const Component*> targets = targetsOf(game, spec);
        std::vector<std::string> selected;
        if (value && value->isList()) {
            for (const Value& item : value->items()) {
                selected.push_back(item.isString() ? item.text() : "#" + item.text());
            }
        }
        auto addRow = [list, &selected](const QString& label, const std::string& data) {
            auto* row = new QListWidgetItem(label, list);
            row->setData(Qt::UserRole, fromUtf8(data));
            row->setFlags(row->flags() | Qt::ItemIsUserCheckable);
            row->setCheckState(std::find(selected.begin(), selected.end(), data) != selected.end()
                                   ? Qt::Checked
                                   : Qt::Unchecked);
        };
        for (const Component* target : targets) {
            addRow(ComponentEditor::componentLabel(*target), target->id);
        }
        for (const std::string& data : selected) {
            if (data.rfind('#', 0) == 0) {
                addRow(ComponentEditor::tr("Number %1 (not in the project)").arg(fromUtf8(data.substr(1))), data);
            }
        }
        list->setMaximumHeight(140);
        QObject::connect(list, &QListWidget::itemChanged, list, [set, list](QListWidgetItem*) {
            Value items = Value::list();
            for (int i = 0; i < list->count(); ++i) {
                if (list->item(i)->checkState() != Qt::Checked) {
                    continue;
                }
                const std::string data = toUtf8(list->item(i)->data(Qt::UserRole).toString());
                items.push(data.rfind('#', 0) == 0 ? Value::plain(data.substr(1))
                                                   : Value::string(data));
            }
            set(std::move(items));
        });
        widget = list;
        break;
    }
    case FieldType::IntegerList: {
        auto* line = new QLineEdit(parent);
        line->setText(integerListText(value));
        line->setPlaceholderText(ComponentEditor::tr("Numbers, separated by commas"));
        QObject::connect(line, &QLineEdit::textEdited, line, [set](const QString& text) {
            if (text.trimmed().isEmpty()) {
                set(std::nullopt);
            } else if (std::optional<Value> list = integerList(text)) {
                set(std::move(*list));
            }
        });
        widget = line;
        break;
    }
    case FieldType::Port: {
        auto* box = new QComboBox(parent);
        const Component* board = boardOf(game, component);
        const std::string type = board ? model::pinTypeName(*board) : std::string();
        const model::DeviceUse use = useOf(spec, component);
        for (const int gpio : model::usablePins(type, use)) {
            box->addItem(fromUtf8(model::portLabel(type, gpio)), gpio);
        }
        const int current = value ? static_cast<int>(value->toInteger().value_or(-1)) : -1;
        if (current >= 0 && box->findData(current) < 0) {
            box->addItem(ComponentEditor::tr("%1 (not usable here)").arg(fromUtf8(model::portLabel(type, current))),
                         current);
        }
        if (current < 0) {
            box->insertItem(0, ComponentEditor::tr("(none)"), -1);
        }
        box->setCurrentIndex(std::max(0, box->findData(current)));
        QObject::connect(box, &QComboBox::currentIndexChanged, box, [set, box](int) {
            const int gpio = box->currentData().toInt();
            set(gpio < 0 ? std::nullopt : std::optional<Value>(Value::integer(gpio)));
        });
        widget = box;
        break;
    }
    }

    return widget;
}

} // namespace ppucconfig::app
