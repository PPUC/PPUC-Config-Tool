#pragma once

#include <QElapsedTimer>
#include <QWidget>

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "model/Game.h"

class QLabel;
class QTimer;

namespace ppucconfig::app {

// What io-boards starts for an LED effect (libppuc's PPUC.cpp, io-boards' WS2812FXEffect): the
// WS2812FX mode, three colors (0xWWRRGGBB), the speed, the options (reverse, gamma, fade rate,
// size), the duration (0: until stopped), and the LEDs it runs on: its segment of the string,
// or the whole string.
struct LedEffectRun {
    uint8_t mode = 0;
    std::array<uint32_t, 3> colors = {0, 0, 0};
    uint16_t speed = 1000;
    uint8_t options = 0;
    int64_t duration = 0;
    int ledCount = 0;
    // Where the LEDs are: the string, and the segment with its first and last LED (from 0);
    // segment 0 is the whole string.
    std::string stringName;
    int64_t segment = 0;
    int64_t first = 0;
    int64_t last = 0;
};

// The run of an LED effect component; nothing for another component.
[[nodiscard]] std::optional<LedEffectRun> ledEffectRun(const model::Game& game,
                                                       const std::string& effectId);
// WS2812FX's name of a mode ("Rainbow Cycle").
[[nodiscard]] QString ledEffectModeName(uint8_t mode);
// As libppuc's BuildWs2812FxOptions().
[[nodiscard]] uint8_t ledEffectOptions(const value::Value& fields);

// An LED effect played by WS2812FX, the library io-boards runs (libs/WS2812FX), on a line of LEDs
// across the widget's width: what the effect will look like on the string. It follows the
// effect as it is edited, asking `source` on every frame; nothing shown while it has none.
class LedEffectPreview : public QWidget {
    Q_OBJECT

public:
    explicit LedEffectPreview(QWidget* parent = nullptr);
    ~LedEffectPreview() override;

    void setSource(std::function<std::optional<LedEffectRun>()> source);
    // Plays this run (again from its start when it differs from the one playing).
    void play(const LedEffectRun& run);

    // For the tests: the effect stepped by `ms` of its own time, and the LEDs' colors (0xRRGGBB).
    void advance(int ms);
    [[nodiscard]] std::vector<uint32_t> colors() const;
    [[nodiscard]] int ledCount() const;

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    struct Strip;
    void tick();
    void start();

    std::function<std::optional<LedEffectRun>()> m_source;
    std::optional<LedEffectRun> m_run;
    std::unique_ptr<Strip> m_strip;
    QTimer* m_timer = nullptr;
    QElapsedTimer m_clock;
    // The effect's own time, in ms since it started.
    uint32_t m_now = 0;
    uint32_t m_started = 0;
};

} // namespace ppucconfig::app
