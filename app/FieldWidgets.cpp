#include "FieldWidgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSpinBox>

#include <algorithm>

#include "ColorEdit.h"
#include "ComponentEditor.h"
#include "model/BoardTypes.h"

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

// The form's texts, translated in its context.
QString fieldTr(const char* text)
{
    return QCoreApplication::translate("ComponentEditor", text);
}

const Component* boardOf(const model::Game& game, const Component& component)
{
    const Value* board = component.fields.find("board");
    return board && board->isString() ? game.find(board->text()) : nullptr;
}

model::DeviceUse useOf(const FieldSpec& spec, const Component& component)
{
    if (spec.use == model::DeviceUse::Output && model::textField(component.fields, "type") == "lamp") {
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

QString fieldText(const model::Game& game, const FieldSpec& spec, const Component& component,
                  const Value* value)
{
    if (!value || value->isNull()) {
        return {};
    }
    switch (spec.type) {
    case FieldType::Reference: {
        const Component* target = value->isString() ? game.find(value->text()) : nullptr;
        if (target) {
            return ComponentEditor::componentLabel(*target);
        }
        return value->toInteger().value_or(0) == 0 ? QString()
                                                   : fieldTr("Number %1").arg(fromUtf8(value->text()));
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
        return fromUtf8(model::portLabel(board ? model::textField(board->fields, "type") : std::string(),
                                         static_cast<int>(value->toInteger().value_or(-1))));
    }
    default:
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
        auto* box = new QSpinBox(parent);
        box->setRange(static_cast<int>(spec.min), static_cast<int>(spec.max));
        box->setValue(value ? static_cast<int>(value->toInteger().value_or(0)) : 0);
        if (!value) {
            box->setSpecialValueText(fieldTr("(not set)"));
            box->setMinimum(static_cast<int>(spec.min) - 1);
            box->setValue(box->minimum());
        }
        QObject::connect(box, &QSpinBox::valueChanged, box, [set, spec](int number) {
            if (number < spec.min) {
                set(std::nullopt);
            } else {
                set(Value::integer(number));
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
    case FieldType::TextList: {
        auto* line = new QLineEdit(parent);
        QStringList words;
        if (value && value->isList()) {
            for (const Value& item : value->items()) {
                words << fromUtf8(item.text());
            }
        }
        line->setText(words.join(QStringLiteral(", ")));
        line->setPlaceholderText(fieldTr("Separated by commas"));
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
            box->addItem(key == "pollEvents" ? fieldTr("Automatic") : fieldTr("(none)"), QString());
        }
        const QString current = value && value->isScalar() ? fromUtf8(value->text()) : QString();
        for (const std::string_view choice : spec.choices) {
            box->addItem(fromView(choice), fromView(choice));
        }
        if (!current.isEmpty() && box->findData(current) < 0) {
            // A value the tool does not offer is kept, not replaced by the first offer.
            box->addItem(fieldTr("%1 (not known to the tool)").arg(current), current);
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
            box->addItem(fieldTr("(none)"), QString());
        }
        const std::vector<const Component*> targets = targetsOf(game, spec);
        for (const Component* target : targets) {
            box->addItem(ComponentEditor::componentLabel(*target), fromUtf8(target->id));
        }
        QString current;
        if (value && value->isString()) {
            current = fromUtf8(value->text());
            if (box->findData(current) < 0) {
                box->addItem(fieldTr("(not in the project)"), current);
            }
        } else if (value && value->toInteger().value_or(0) != 0) {
            // A number from a hand-written file that names nothing the project has.
            current = QStringLiteral("#") + fromUtf8(value->text());
            box->addItem(fieldTr("Number %1 (not in the project)").arg(fromUtf8(value->text())),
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
                addRow(fieldTr("Number %1 (not in the project)").arg(fromUtf8(data.substr(1))), data);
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
        line->setPlaceholderText(fieldTr("Numbers, separated by commas"));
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
        const std::string type = board ? model::textField(board->fields, "type") : std::string();
        const model::DeviceUse use = useOf(spec, component);
        for (const int gpio : model::usablePins(type, use)) {
            box->addItem(fromUtf8(model::portLabel(type, gpio)), gpio);
        }
        const int current = value ? static_cast<int>(value->toInteger().value_or(-1)) : -1;
        if (current >= 0 && box->findData(current) < 0) {
            box->addItem(fieldTr("%1 (not usable here)").arg(fromUtf8(model::portLabel(type, current))),
                         current);
        }
        if (current < 0) {
            box->insertItem(0, fieldTr("(none)"), -1);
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
