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
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cctype>
#include <map>

#include "LuaEditor.h"
#include "model/BoardTypes.h"
#include "model/IniKeys.h"
#include "model/Schema.h"
#include "runtime/RuntimePart.h"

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
QString fieldHelp(const std::string& key)
{
    static const std::map<std::string, const char*> help = {
        {"maxPulseTime",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "The longest the board keeps the output on, in ms, whatever the host "
                           "says. 0: no limit, which a coil needs hold power or a hold winding "
                           "for.")},
        {"minPulseTime",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "The shortest pulse in ms: an off arriving earlier waits. For a coil "
                           "fired by a fast-flip switch (a sling, a jet) it is the kick length.")},
        {"fastFlipSwitch",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "The switch that fires this output on the board itself, without "
                           "waiting for the host: a flipper button, a sling or jet switch.")},
        {"stopSwitches",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "Switches that cut this output the moment they close: a flipper's "
                           "end-of-stroke switch, the ends of a motor's travel.")},
        {"holdWinding",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "This output is the hold winding of a pair driven as two outputs, "
                           "wound to stay on: it needs no maximum pulse time.")},
        {"dualWinding",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "A coil with its own hold winding and an end-of-stroke contact that "
                           "hands over to it.")},
        {"ignoreGameOn",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "Runs with no game running, as a gun search at boot does. The coin "
                           "door still cuts it.")},
        {"romSpeed",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "A motor whose speed the ROM varies by pulsing it: ppuc measures it "
                           "and the board runs the motor at that share of its power.")},
        {"ballSearch",
         QT_TRANSLATE_NOOP("ComponentEditor", "Pulsed by ppuc's ball search.")},
        {"debounceMode",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "fastFlip: for a flipper button, reported at its first edge.")},
        {"button",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "A cabinet button: not counted as play when ppuc decides the machine "
                           "is idle.")},
        {"pollEvents",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "Whether the host asks the board for its switches. Automatic: when a "
                           "switch is on it.")},
        {"slowSwitches",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "Polled every eighth cycle: for a board without latency-critical "
                           "switches, so the ones driving flippers answer sooner.")},
        {"firstInChain",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "Answers first among the boards polled every cycle, for a switch the "
                           "ROM answers with a coil.")},
        {"virtual",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "Declared, not built: the host owns its switches (the tilt inhibit).")},
        {"enabled",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "Off: kept in the project and left out of the game folder, with "
                           "everything that belongs to it.")},
        {"ledRole",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "Which list of its string the LED is in. A segment LED is described "
                           "by a segment of the string and not written on its own.")},
        {"ioBoards.boardFlippers",
         QT_TRANSLATE_NOOP("ComponentEditor",
                           "The boards drive the flippers themselves from game start to game "
                           "over. Each flipper's button, end-of-stroke switch and windings must "
                           "be on one board.")},
    };
    const auto it = help.find(key);
    return it == help.end() ? QString() : ComponentEditor::tr(it->second);
}

// The components a reference may name, by number.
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

// "1, 2, 3" as a list of numbers; nothing when the text is empty or not numbers.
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
    if (page == "ini") {
        return tr("ppuc.ini");
    }
    return tr("Game");
}

QWidget* ComponentEditor::fieldWidget(const QString& key) const
{
    return m_content->findChild<QWidget*>(key);
}

void ComponentEditor::emitEdit(edit::Command command)
{
    if (!m_filling && m_handler && !command.isEmpty()) {
        m_handler(std::move(command));
    }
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
    }
    return {};
}

QString ComponentEditor::componentLabel(const Component& component)
{
    const Value& fields = component.fields;
    QString number;
    if (fields.find("number")) {
        number = QString::number(model::intField(fields, "number"));
    } else if (component.kind == ComponentKind::Rule) {
        number = QString::number(model::intField(fields, "weight"));
    }
    const QString name = fromUtf8(model::textField(
        fields, component.kind == ComponentKind::Rule ? "title" : "description"));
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
        {"title", QT_TRANSLATE_NOOP("ComponentEditor", "Title")},
        {"description", QT_TRANSLATE_NOOP("ComponentEditor", "Name")},
        {"number", QT_TRANSLATE_NOOP("ComponentEditor", "Number")},
        {"board", QT_TRANSLATE_NOOP("ComponentEditor", "Board")},
        {"port", QT_TRANSLATE_NOOP("ComponentEditor", "Connector")},
        {"type", QT_TRANSLATE_NOOP("ComponentEditor", "Type")},
        {"debounce", QT_TRANSLATE_NOOP("ComponentEditor", "Debounce (ms)")},
        {"debounceMode", QT_TRANSLATE_NOOP("ComponentEditor", "Debounce mode")},
        {"button", QT_TRANSLATE_NOOP("ComponentEditor", "Cabinet button")},
        {"power", QT_TRANSLATE_NOOP("ComponentEditor", "Power (0-255)")},
        {"minPulseTime", QT_TRANSLATE_NOOP("ComponentEditor", "Minimum pulse (ms)")},
        {"maxPulseTime", QT_TRANSLATE_NOOP("ComponentEditor", "Maximum pulse (ms)")},
        {"holdPower", QT_TRANSLATE_NOOP("ComponentEditor", "Hold power (0-255)")},
        {"holdPowerActivationTime", QT_TRANSLATE_NOOP("ComponentEditor", "Hold power after (ms)")},
        {"fastFlipSwitch", QT_TRANSLATE_NOOP("ComponentEditor", "Fast-flip switch")},
        {"stopSwitches", QT_TRANSLATE_NOOP("ComponentEditor", "Stop switches")},
        {"ballSearch", QT_TRANSLATE_NOOP("ComponentEditor", "Ball search")},
        {"dualWinding", QT_TRANSLATE_NOOP("ComponentEditor", "Dual-wound coil")},
        {"holdWinding", QT_TRANSLATE_NOOP("ComponentEditor", "Hold winding")},
        {"ignoreGameOn", QT_TRANSLATE_NOOP("ComponentEditor", "Runs without game on")},
        {"romSpeed", QT_TRANSLATE_NOOP("ComponentEditor", "Speed set by the ROM")},
        {"pollEvents", QT_TRANSLATE_NOOP("ComponentEditor", "Polled for switches")},
        {"slowSwitches", QT_TRANSLATE_NOOP("ComponentEditor", "Slow switches")},
        {"firstInChain", QT_TRANSLATE_NOOP("ComponentEditor", "First in chain")},
        {"virtual", QT_TRANSLATE_NOOP("ComponentEditor", "Host-owned (not built)")},
        {"ledType", QT_TRANSLATE_NOOP("ComponentEditor", "LED type")},
        {"brightness", QT_TRANSLATE_NOOP("ComponentEditor", "Brightness (0-255)")},
        {"amount", QT_TRANSLATE_NOOP("ComponentEditor", "Number of LEDs")},
        {"lightUp", QT_TRANSLATE_NOOP("ComponentEditor", "Light up (ms)")},
        {"afterGlow", QT_TRANSLATE_NOOP("ComponentEditor", "After glow (ms)")},
        {"ledNumber", QT_TRANSLATE_NOOP("ComponentEditor", "Position in the string")},
        {"ledRole", QT_TRANSLATE_NOOP("ComponentEditor", "Role")},
        {"color", QT_TRANSLATE_NOOP("ComponentEditor", "Color")},
        {"ledKind", QT_TRANSLATE_NOOP("ComponentEditor", "LED kind")},
        {"name", QT_TRANSLATE_NOOP("ComponentEditor", "Machine name")},
        {"effect", QT_TRANSLATE_NOOP("ComponentEditor", "Effect")},
        {"duration", QT_TRANSLATE_NOOP("ComponentEditor", "Duration (ms)")},
        {"frequency", QT_TRANSLATE_NOOP("ComponentEditor", "Frequency")},
        {"minIntensity", QT_TRANSLATE_NOOP("ComponentEditor", "Minimum intensity")},
        {"maxIntensity", QT_TRANSLATE_NOOP("ComponentEditor", "Maximum intensity")},
        {"mode", QT_TRANSLATE_NOOP("ComponentEditor", "Mode")},
        {"priority", QT_TRANSLATE_NOOP("ComponentEditor", "Priority")},
        {"repeat", QT_TRANSLATE_NOOP("ComponentEditor", "Repeat")},
        {"speed", QT_TRANSLATE_NOOP("ComponentEditor", "Speed")},
        {"segment", QT_TRANSLATE_NOOP("ComponentEditor", "Segment")},
        {"reverse", QT_TRANSLATE_NOOP("ComponentEditor", "Reverse")},
        {"activeLow", QT_TRANSLATE_NOOP("ComponentEditor", "Active low")},
        {"rows", QT_TRANSLATE_NOOP("ComponentEditor", "Rows")},
        {"on", QT_TRANSLATE_NOOP("ComponentEditor", "On")},
        {"weight", QT_TRANSLATE_NOOP("ComponentEditor", "Order")},
        {"editorMode", QT_TRANSLATE_NOOP("ComponentEditor", "Edited as")},
        {"enabled", QT_TRANSLATE_NOOP("ComponentEditor", "Enabled")},
        {"notes", QT_TRANSLATE_NOOP("ComponentEditor", "Notes")},
        {"ioBoards.platform", QT_TRANSLATE_NOOP("ComponentEditor", "Platform")},
        {"ini.Game.Rom", QT_TRANSLATE_NOOP("ComponentEditor", "ROM")},
        {"ini.Game.Engine", QT_TRANSLATE_NOOP("ComponentEditor", "Engine")},
        {"ioBoards.coinDoorClosedSwitch",
         QT_TRANSLATE_NOOP("ComponentEditor", "Coin door closed switch")},
        {"ioBoards.gameOnSolenoid", QT_TRANSLATE_NOOP("ComponentEditor", "Game-on solenoid")},
        {"ioBoards.boardFlippers",
         QT_TRANSLATE_NOOP("ComponentEditor", "Flippers driven by the boards")},
        {"ioBoards.serialPort", QT_TRANSLATE_NOOP("ComponentEditor", "Serial port")},
        {"ini.Game.AltSoundHardware",
         QT_TRANSLATE_NOOP("ComponentEditor", "AltSound hardware (without a ROM)")},
        {"gameYaml.kit", QT_TRANSLATE_NOOP("ComponentEditor", "Load PPUC's game kit")},
        {"gameYaml.tilt.switches", QT_TRANSLATE_NOOP("ComponentEditor", "Tilt switches")},
        {"gameYaml.ballSave.seconds", QT_TRANSLATE_NOOP("ComponentEditor", "Duration (s)")},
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

void ComponentEditor::setIssues(const std::vector<validate::Issue>& issues)
{
    if (!m_issues) {
        return;
    }
    QStringList lines;
    std::map<std::string, QStringList> byField;
    for (const validate::Issue& issue : issues) {
        if (issue.componentId != m_id) {
            continue;
        }
        const QString text = fromUtf8(issue.message);
        lines << (issue.severity == validate::Severity::Error ? tr("Error: %1") : tr("Warning: %1"))
                     .arg(text);
        if (!issue.field.empty()) {
            byField[issue.field] << text;
        }
    }
    m_issues->setText(lines.join(QLatin1Char('\n')));
    m_issues->setVisible(!lines.isEmpty());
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

void ComponentEditor::rebuild()
{
    m_filling = true;
    // The old form goes as a whole: its widgets hold lambdas over the component they showed.
    QLayoutItem* item = nullptr;
    while ((item = m_layout->takeAt(0)) != nullptr) {
        if (QWidget* widget = item->widget()) {
            // Hidden now, deleted later: it may be the widget whose signal led here.
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    m_issues = nullptr;
    m_form = nullptr;
    m_others = nullptr;
    m_lua = nullptr;

    const Component* component = m_game ? m_game->find(m_id) : nullptr;
    if (!component) {
        auto* empty = new QLabel(tr("Choose a board, a device or a rule on the left."), m_content);
        empty->setAlignment(Qt::AlignCenter);
        m_layout->addWidget(empty);
        m_filling = false;
        return;
    }

    QString heading = component->kind == ComponentKind::Game ? fromUtf8(m_game->title())
                                                             : componentLabel(*component);
    if (component->kind == ComponentKind::Game && !m_page.empty()) {
        heading = pageTitle(m_page) + QStringLiteral(" - ") + heading;
    }
    auto* title = new QLabel(QStringLiteral("<b>%1</b>").arg(heading.toHtmlEscaped()), m_content);
    m_layout->addWidget(title);
    m_issues = new QLabel(m_content);
    m_issues->setWordWrap(true);
    m_issues->setStyleSheet(QStringLiteral("color: #b02020;"));
    m_issues->hide();
    m_layout->addWidget(m_issues);

    auto* formWidget = new QWidget(m_content);
    m_form = new QFormLayout(formWidget);
    m_layout->addWidget(formWidget);
    for (const FieldSpec& spec : model::fieldsOf(component->kind)) {
        if (component->kind == ComponentKind::Game && spec.page != m_page) {
            continue;
        }
        addField({spec, *component, model::fieldAt(component->fields, spec.key)});
    }
    if (component->kind == ComponentKind::Game) {
        if (m_page == "tilt" || m_page == "ballSave" || m_page == "emGame") {
            auto* note = new QLabel(
                tr("Fields not set are not written, and ppuc uses its own default for them."),
                m_content);
            note->setWordWrap(true);
            m_layout->insertWidget(2, note);
        } else if (m_page == "switchGroups") {
            addSwitchGroups();
        } else if (m_page == "coilGiMappings") {
            addCoilGiMappings();
        } else if (m_page == "ini") {
            addIniSettings();
        }
    }
    addOtherFields();
    if (component->kind == ComponentKind::Rule) {
        addRuleEditor();
    } else {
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
    QWidget* widget = nullptr;
    auto set = [this, id, key](std::optional<Value> newValue) {
        emitEdit(edit::setField(*m_game, id, key, std::move(newValue)));
    };

    switch (spec.type) {
    case FieldType::Integer: {
        auto* box = new QSpinBox(m_content);
        box->setRange(static_cast<int>(spec.min), static_cast<int>(spec.max));
        box->setValue(value ? static_cast<int>(value->toInteger().value_or(0)) : 0);
        if (!value) {
            box->setSpecialValueText(tr("(not set)"));
            box->setMinimum(static_cast<int>(spec.min) - 1);
            box->setValue(box->minimum());
        }
        connect(box, &QSpinBox::valueChanged, this, [set, spec](int number) {
            if (number < spec.min) {
                set(std::nullopt);
            } else {
                set(Value::integer(number));
            }
        });
        widget = box;
        break;
    }
    case FieldType::Decimal:
    case FieldType::Text:
    case FieldType::Color: {
        auto* line = new QLineEdit(m_content);
        line->setText(value && value->isScalar() ? fromUtf8(value->text()) : QString());
        const bool wasString = !value || value->isString() || spec.type != FieldType::Decimal;
        connect(line, &QLineEdit::textEdited, this, [set, wasString](const QString& text) {
            const std::string bytes = toUtf8(text);
            set(wasString ? Value::string(bytes) : Value::plain(bytes));
        });
        widget = line;
        if (spec.type == FieldType::Color) {
            line->setInputMask(QString());
            line->setPlaceholderText(tr("RRGGBB, or WWRRGGBB on a string with white"));
        }
        break;
    }
    case FieldType::Flag:
    case FieldType::Boolean: {
        auto* box = new QCheckBox(m_content);
        const bool isEnabledField = key == "enabled";
        box->setChecked(value ? value->toBool().value_or(false)
                              : (isEnabledField ? true : false));
        const bool always = spec.type == FieldType::Boolean && !isEnabledField;
        connect(box, &QCheckBox::toggled, this, [set, always, isEnabledField](bool checked) {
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
        auto* box = new QComboBox(m_content);
        if (spec.optional) {
            box->addItem(key == "pollEvents" ? tr("Automatic") : tr("(none)"), QString());
        }
        const QString current = value && value->isScalar() ? fromUtf8(value->text()) : QString();
        for (const std::string_view choice : spec.choices) {
            box->addItem(fromView(choice), fromView(choice));
        }
        if (!current.isEmpty() && box->findData(current) < 0) {
            // A value the tool does not offer is kept, not replaced by the first offer.
            box->addItem(tr("%1 (not known to the tool)").arg(current), current);
        }
        box->setCurrentIndex(std::max(0, box->findData(current)));
        const bool wasString = value && value->isString();
        connect(box, &QComboBox::currentIndexChanged, this, [set, box, wasString](int) {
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
        auto* box = new QComboBox(m_content);
        if (spec.optional) {
            box->addItem(tr("(none)"), QString());
        }
        const std::vector<const Component*> targets = targetsOf(*m_game, spec);
        for (const Component* target : targets) {
            box->addItem(componentLabel(*target), fromUtf8(target->id));
        }
        QString current;
        if (value && value->isString()) {
            current = fromUtf8(value->text());
            if (box->findData(current) < 0) {
                box->addItem(tr("(not in the project)"), current);
            }
        } else if (value && value->toInteger().value_or(0) != 0) {
            // A number from a hand-written file that names nothing the project has.
            current = QStringLiteral("#") + fromUtf8(value->text());
            box->addItem(tr("Number %1 (not in the project)").arg(fromUtf8(value->text())),
                         current);
        }
        box->setCurrentIndex(std::max(0, box->findData(current)));
        const bool zeroForNone = key == "fastFlipSwitch";
        connect(box, &QComboBox::currentIndexChanged, this, [set, box, zeroForNone](int) {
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
        auto* list = new QListWidget(m_content);
        const std::vector<const Component*> targets = targetsOf(*m_game, spec);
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
            addRow(componentLabel(*target), target->id);
        }
        for (const std::string& data : selected) {
            if (data.rfind('#', 0) == 0) {
                addRow(tr("Number %1 (not in the project)").arg(fromUtf8(data.substr(1))), data);
            }
        }
        list->setMaximumHeight(140);
        connect(list, &QListWidget::itemChanged, this, [set, list](QListWidgetItem*) {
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
        auto* line = new QLineEdit(m_content);
        line->setText(integerListText(value));
        line->setPlaceholderText(tr("Numbers, separated by commas"));
        connect(line, &QLineEdit::textEdited, this, [set](const QString& text) {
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
        auto* box = new QComboBox(m_content);
        const Value* boardReference = component.fields.find("board");
        const Component* board = boardReference && boardReference->isString()
                                     ? m_game->find(boardReference->text())
                                     : nullptr;
        const std::string type = board ? model::textField(board->fields, "type") : std::string();
        model::DeviceUse use = spec.use;
        if (use == model::DeviceUse::Output && model::textField(component.fields, "type") == "lamp") {
            use = model::DeviceUse::Lamp;
        }
        for (const int gpio : model::usablePins(type, use)) {
            box->addItem(fromUtf8(model::portLabel(type, gpio)), gpio);
        }
        const int current = value ? static_cast<int>(value->toInteger().value_or(-1)) : -1;
        if (current >= 0 && box->findData(current) < 0) {
            box->addItem(tr("%1 (not usable here)").arg(fromUtf8(model::portLabel(type, current))),
                         current);
        }
        if (current < 0) {
            box->insertItem(0, tr("(none)"), -1);
        }
        box->setCurrentIndex(std::max(0, box->findData(current)));
        connect(box, &QComboBox::currentIndexChanged, this, [set, box](int) {
            const int gpio = box->currentData().toInt();
            set(gpio < 0 ? std::nullopt : std::optional<Value>(Value::integer(gpio)));
        });
        widget = box;
        break;
    }
    }

    widget->setObjectName(fromUtf8(key));
    widget->setProperty("fieldKey", fromUtf8(key));
    const QString help = fieldHelp(key);
    widget->setProperty("fieldHelp", help);
    widget->setToolTip(help);
    m_form->addRow(fieldLabel(component.kind, key), widget);
}

void ComponentEditor::addOtherFields()
{
    const Component* component = m_game->find(m_id);
    // The fields no form field covers. The game's are its whole files, too much to list.
    if (component->kind == ComponentKind::Game) {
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
    m_layout->addWidget(new QLabel(tr("Other fields"), m_content));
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
    m_layout->addWidget(m_others);
}

void ComponentEditor::addRuleEditor()
{
    const Component* rule = m_game->find(m_id);
    const auto blockly = rule->attachments.find("blockly.json");
    if (blockly != rule->attachments.end() && model::textField(rule->fields, "editorMode") ==
                                                  "blockly") {
        auto* note = new QLabel(tr("This rule was built with Blockly in config-tool; its Lua is "
                                   "what the blocks generated. The blocks are kept, but a change "
                                   "of the Lua here does not reach them."),
                                m_content);
        note->setWordWrap(true);
        m_layout->addWidget(note);
    }
    m_lua = new LuaEditor(m_content);
    m_lua->setGame(*m_game);
    const auto lua = rule->attachments.find("lua");
    m_lua->setText(lua == rule->attachments.end() ? QString() : fromUtf8(lua->second));
    const std::string id = m_id;
    connect(m_lua, &LuaEditor::textEdited, this, [this, id](const QString& text) {
        if (!m_filling) {
            emitEdit(edit::setAttachment(*m_game, id, "lua", toUtf8(text)));
        }
    });
    m_layout->addWidget(m_lua, 1);
}

void ComponentEditor::showLuaLine(int line)
{
    if (m_lua && line > 0) {
        m_lua->goToLine(line);
    }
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
    const Value* groups = model::fieldAt(m_game->game().fields, path);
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
            table->setItem(row, 1, new QTableWidgetItem(integerListText(group.second.find(
                                       "switches"))));
        }
    }
    // The table as the map, keeping what else a group has; a group without switches or name is
    // not written.
    auto commit = [this, table, id, path] {
        const Value* old = model::fieldAt(m_game->game().fields, path);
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
            entry.set("switches", std::move(*list));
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
    const Value* mappings = model::fieldAt(m_game->game().fields, path);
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

void ComponentEditor::addIniSettings()
{
    auto* note = new QLabel(tr("The settings ppuc-pinmame reads from the game folder's ppuc.ini. "
                               "A setting left empty is not written, and ppuc uses its own "
                               "default; the grey text is the value ppuc's reference file "
                               "gives as an example. Hover over a setting for what it does."),
                            m_content);
    note->setWordWrap(true);
    m_layout->addWidget(note);

    const std::string id = m_id;
    const Value* stored = model::fieldAt(m_game->game().fields, runtime::kGameIni);
    auto storedValue = [stored](std::string_view section, std::string_view key) -> const Value* {
        const Value* entries = stored ? stored->find(section) : nullptr;
        return entries && entries->isMap() ? entries->find(key) : nullptr;
    };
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
        if (!options.empty()) {
            auto* box = new QComboBox(m_content);
            box->addItem(spec && !spec->example.empty()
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
        form->addRow(fromUtf8(key), widget);
    };

    for (const model::IniSection& section : model::iniSections()) {
        auto* box = new QGroupBox(fromView(section.name), m_content);
        box->setToolTip(fromView(section.description));
        auto* form = new QFormLayout(box);
        for (const model::IniKey& key : model::iniKeys()) {
            if (key.section == section.name) {
                addKey(form, std::string(key.section), std::string(key.key), &key);
            }
        }
        m_layout->addWidget(box);
    }

    // Keys the reference does not have (an older or newer ppuc, a key only libdmdutil reads).
    if (stored && stored->isMap()) {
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
