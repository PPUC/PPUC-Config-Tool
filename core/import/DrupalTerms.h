#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace ppucconfig::dcd {

// A taxonomy term of config-tool's site: vocabularies platform, i_o_board, pwm_device, led_type,
// led_role, led_kind, switch_debounce_mode, fx_modes and pwm_effects.
struct DrupalTerm {
    std::string_view uuid;
    std::string_view vocabulary;
    std::string_view name;
    // fx_modes and pwm_effects: field_number (the WS2812FX mode, the PWM effect);
    // led_type: field_ppuc_type. -1 for the others.
    int64_t number = -1;
};

[[nodiscard]] const std::vector<DrupalTerm>& drupalTerms();
[[nodiscard]] const DrupalTerm* drupalTerm(std::string_view uuid);

} // namespace ppucconfig::dcd
