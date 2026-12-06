#include "LedEffectPreview.h"

#include <QPainter>
#include <QTimer>

#include <algorithm>

#include "WS2812FX.h"

namespace ppucconfig::app {

using model::Component;
using model::ComponentKind;
using value::Value;

namespace {

// RGBW: an effect's white shows as on an RGBW string.
constexpr neoPixelType kStripType = NEO_GRBW;
constexpr int kMaxLeds = 1024;
// Between two plays of an effect with a duration: dark, so the end is seen.
constexpr uint32_t kPauseMs = 600;

WS2812FX& names()
{
    static WS2812FX strip(1, 0, kStripType, 1, 1);
    return strip;
}

uint32_t colorOf(const std::string& text)
{
    std::string hex = text;
    if (!hex.empty() && hex.front() == '#') {
        hex.erase(0, 1);
    }
    try {
        return static_cast<uint32_t>(std::stoul(hex, nullptr, 16));
    } catch (...) {
        return 0;
    }
}

bool operator==(const LedEffectRun& a, const LedEffectRun& b)
{
    return a.mode == b.mode && a.colors == b.colors && a.speed == b.speed &&
           a.options == b.options && a.duration == b.duration && a.ledCount == b.ledCount;
}

} // namespace

QString ledEffectModeName(uint8_t mode)
{
    if (mode >= names().getModeCount()) {
        return {};
    }
    return QString::fromLatin1(reinterpret_cast<const char*>(names().getModeName(mode)));
}

uint8_t ledEffectOptions(const Value& fields)
{
    // libppuc's BuildWs2812FxOptions(): reverse, gamma, fade rate, size.
    uint32_t options = 0;
    if (model::intField(fields, "reverse") != 0) {
        options |= 0x80u;
    }
    if (const Value* gamma = fields.find("gamma"); gamma && gamma->isScalar() &&
                                                    (gamma->text() == "true" || gamma->text() == "1")) {
        options |= 0x08u;
    }
    if (fields.find("fadeRate")) {
        options |= (static_cast<uint32_t>(model::intField(fields, "fadeRate")) & 0x07u) << 4;
    }
    if (fields.find("size")) {
        options |= (static_cast<uint32_t>(model::intField(fields, "size")) & 0x03u) << 1;
    }
    return static_cast<uint8_t>(options);
}

std::optional<LedEffectRun> ledEffectRun(const model::Game& game, const std::string& effectId)
{
    const Component* effect = game.find(effectId);
    if (!effect || effect->kind != ComponentKind::LedEffect) {
        return std::nullopt;
    }
    LedEffectRun run;
    const int64_t mode = model::intField(effect->fields, "effect");
    run.mode = mode >= 0 && mode < names().getModeCount() ? static_cast<uint8_t>(mode) : 0;
    if (const Value* colors = effect->fields.find("colors"); colors && colors->isList()) {
        for (std::size_t i = 0; i < colors->items().size() && i < run.colors.size(); ++i) {
            run.colors[i] = colorOf(colors->items()[i].text());
        }
    }
    run.speed = static_cast<uint16_t>(
        std::clamp<int64_t>(model::intField(effect->fields, "speed", 1000), 1, 65535));
    run.options = ledEffectOptions(effect->fields);
    run.duration = std::max<int64_t>(model::intField(effect->fields, "duration"), 0);

    // Its LEDs: the segment it names, else the whole string.
    const Value* stringRef = effect->fields.find("string");
    const Component* string =
        stringRef && stringRef->isString() ? game.find(stringRef->text()) : nullptr;
    const std::string stringName =
        string ? model::textField(string->fields, "description") : std::string();
    const int64_t amount = string ? model::intField(string->fields, "amount") : 0;
    const int64_t segment = model::intField(effect->fields, "segment");
    run.ledCount = static_cast<int>(std::clamp<int64_t>(amount, 0, kMaxLeds));
    run.stringName = stringName;
    run.last = amount - 1;
    if (string && segment > 0) {
        if (const Value* segments = string->fields.find("segments");
            segments && segments->isList()) {
            for (const Value& range : segments->items()) {
                if (model::intField(range, "number") == segment) {
                    const int64_t from = model::intField(range, "from");
                    const int64_t to = model::intField(range, "to");
                    run.ledCount =
                        static_cast<int>(std::clamp<int64_t>(to - from + 1, 0, kMaxLeds));
                    run.segment = segment;
                    run.first = from;
                    run.last = to;
                }
            }
        }
    }
    return run;
}

struct LedEffectPreview::Strip {
    explicit Strip(int leds)
        : fx(static_cast<uint16_t>(std::max(leds, 1)), 0, kStripType, 1, 1)
    {
        fx.init();
    }
    WS2812FX fx;
};

LedEffectPreview::LedEffectPreview(QWidget* parent)
    : QWidget(parent)
    , m_timer(new QTimer(this))
{
    setObjectName(QStringLiteral("ledEffectPreview"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_timer->setInterval(30);
    connect(m_timer, &QTimer::timeout, this, &LedEffectPreview::tick);
    m_clock.start();
}

LedEffectPreview::~LedEffectPreview() = default;

void LedEffectPreview::setSource(std::function<std::optional<LedEffectRun>()> source)
{
    m_source = std::move(source);
    if (m_source) {
        if (const std::optional<LedEffectRun> run = m_source()) {
            play(*run);
        }
    }
}

void LedEffectPreview::play(const LedEffectRun& run)
{
    if (m_run && *m_run == run && m_strip) {
        m_run = run;
        return;
    }
    m_run = run;
    m_strip = std::make_unique<Strip>(run.ledCount);
    start();
    update();
}

void LedEffectPreview::start()
{
    if (!m_strip || !m_run) {
        return;
    }
    m_started = m_now;
    WS2812FX& fx = m_strip->fx;
    ws2812fxSetMillis(m_now);
    fx.setSegment(0, 0, static_cast<uint16_t>(fx.getLength() - 1), m_run->mode,
                  m_run->colors.data(), m_run->speed, m_run->options);
    fx.resetSegmentRuntimes();
    fx.setBrightness(255);
    fx.start();
    fx.trigger();
    fx.service();
}

void LedEffectPreview::advance(int ms)
{
    if (!m_strip || !m_run) {
        return;
    }
    // In steps a board's loop could take, so that time-based modes see each moment.
    for (int left = ms; left > 0; left -= 10) {
        m_now += static_cast<uint32_t>(std::min(left, 10));
        // An effect with a duration ends, stays dark a moment and starts again.
        if (m_run->duration > 0 && m_now - m_started >= m_run->duration + kPauseMs) {
            start();
        } else if (m_run->duration > 0 && m_now - m_started >= m_run->duration) {
            m_strip->fx.clear();
            continue;
        }
        ws2812fxSetMillis(m_now);
        m_strip->fx.service();
    }
}

void LedEffectPreview::tick()
{
    if (m_source) {
        if (const std::optional<LedEffectRun> run = m_source()) {
            play(*run);
        } else {
            m_run.reset();
            m_strip.reset();
        }
    }
    const qint64 elapsed = m_clock.restart();
    advance(static_cast<int>(std::clamp<qint64>(elapsed, 0, 200)));
    update();
}

std::vector<uint32_t> LedEffectPreview::colors() const
{
    if (!m_strip) {
        return {};
    }
    WS2812FX& fx = m_strip->fx;
    std::vector<uint32_t> colors(fx.getLength());
    const uint8_t* pixels = fx.getPixels();
    // NEO_GRBW: green, red, blue, white; white mixed into the three.
    for (std::size_t i = 0; i < colors.size(); ++i) {
        const uint8_t* p = pixels + 4 * i;
        const uint32_t white = p[3];
        const auto mix = [white](uint32_t value) { return std::min<uint32_t>(255, value + white); };
        colors[i] = (mix(p[1]) << 16) | (mix(p[0]) << 8) | mix(p[2]);
    }
    return colors;
}

int LedEffectPreview::ledCount() const
{
    return m_run && m_strip ? m_run->ledCount : 0;
}

QSize LedEffectPreview::sizeHint() const
{
    return {400, 64};
}

QSize LedEffectPreview::minimumSizeHint() const
{
    return {120, 64};
}

void LedEffectPreview::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF area = QRectF(rect()).adjusted(1, 1, -1, -1);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x14, 0x14, 0x16));
    painter.drawRoundedRect(area, 6, 6);
    const QRectF line = area.adjusted(8, 6, -8, -22);
    QFont font = painter.font();
    font.setPixelSize(11);
    painter.setFont(font);
    painter.setPen(QColor(0xb0, 0xb0, 0xb0));
    const QRectF caption = area.adjusted(10, area.height() - 20, -10, -4);
    if (!m_run || m_run->ledCount <= 0 || !m_strip) {
        painter.drawText(caption, Qt::AlignLeft | Qt::AlignVCenter,
                         tr("No LEDs: give the string its number of LEDs to see the effect."));
        return;
    }
    // Positions counted from 1, as the tool shows them.
    const QString mode = ledEffectModeName(m_run->mode);
    const QString string = QString::fromStdString(m_run->stringName);
    painter.drawText(caption, Qt::AlignLeft | Qt::AlignVCenter,
                     m_run->segment > 0
                         ? tr("%1 on segment %2 of %3, LEDs %4 to %5, as io-boards plays it")
                               .arg(mode)
                               .arg(m_run->segment)
                               .arg(string)
                               .arg(m_run->first + 1)
                               .arg(m_run->last + 1)
                         : tr("%1 on all %2 LEDs of %3, as io-boards plays it")
                               .arg(mode)
                               .arg(m_run->ledCount)
                               .arg(string));
    // The LEDs in a line across the whole width, as large as the width lets them be.
    const std::vector<uint32_t> leds = colors();
    const double step = line.width() / static_cast<double>(leds.size());
    const double size = std::clamp(step * 0.8, 1.5, std::min(18.0, line.height()));
    const double y = line.center().y();
    for (std::size_t i = 0; i < leds.size(); ++i) {
        const QColor color((leds[i] >> 16) & 0xFF, (leds[i] >> 8) & 0xFF, leds[i] & 0xFF);
        const QPointF centre(line.left() + step * (static_cast<double>(i) + 0.5), y);
        if (leds[i] == 0) {
            // An LED that is off: its place, faintly.
            painter.setPen(QPen(QColor(0x40, 0x40, 0x44), 1));
            painter.setBrush(Qt::NoBrush);
        } else {
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
        }
        painter.drawEllipse(centre, size / 2, size / 2);
    }
}

void LedEffectPreview::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    m_clock.restart();
    m_timer->start();
}

void LedEffectPreview::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    m_timer->stop();
}

} // namespace ppucconfig::app
