#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ppucconfig::wizard {

// Switch and coil numbers fixed by the platform rather than read off a manual, as config-tool's
// PlatformNumbers.php. A matrix switch is column x 10 + row and a coil its solenoid number, both
// straight from the manual; the switches outside the matrix and the flipper windings are not.
// The ROM reads and drives them at numbers PinMAME defines per platform, and one on the wrong
// number looks exactly like broken hardware. A platform not listed here knows nothing, and the
// wizard refuses rather than falling back to WPC's numbers.

// Whether anything is known about the platform's non-matrix switches.
[[nodiscard]] bool isKnownPlatform(std::string_view platform);
// The direct (dedicated) switches: number to its conventional name; empty when unknown.
[[nodiscard]] const std::map<int, std::string>& directSwitches(std::string_view platform);
// The flipper positions the platform defines, in a stable order (lowerRight, lowerLeft, ...).
[[nodiscard]] std::vector<std::string> flipperPositions(std::string_view platform);
// The button switch the ROM reads for a flipper position; nothing when unknown, never a guess.
[[nodiscard]] std::optional<int> flipperButtonNumber(std::string_view platform,
                                                     std::string_view position);
// The end-of-stroke switch of a flipper position; nothing when unknown.
[[nodiscard]] std::optional<int> flipperEosNumber(std::string_view platform,
                                                  std::string_view position);
// The number PinMAME drives a flipper winding on, given the manual's (WPC prints the lower
// flippers as 29-32 and PinMAME drives them as 45-48). A number the platform does not move is
// returned as it is.
[[nodiscard]] int flipperCoilNumber(std::string_view platform, int manualNumber);

// Power and pulse times, as config-tool's DeviceDefaults.php. The solenoid type of the manual's
// table sets the drive power; nothing is inferred from a description or a part number.
inline constexpr const char* kClassHighPower = "highPower";
inline constexpr const char* kClassLowPower = "lowPower";
inline constexpr const char* kClassGeneralPurpose = "genPurpose";
// The classes a coil may declare. Flasher is absent: a flasher is an LED, never a PWM output.
[[nodiscard]] const std::vector<std::string>& coilClasses();
[[nodiscard]] bool isKnownCoilClass(std::string_view coilClass);
// The device types a coil entry may declare (the output types without flasher).
[[nodiscard]] const std::vector<std::string>& coilTypes();

// On WPC all three solenoid types run their coils from +50 V; the type names the driver
// transistor, not the voltage. On a 48 V rail that is full power for all three.
inline constexpr int kCoilPower = 255;
// The bound of an ordinary coil: too short breaks gameplay visibly, too long burns silently.
inline constexpr int kMaxPulseTimeMs = 150;
// How long a slingshot or pop bumper its own switch fires on the board kicks.
inline constexpr int kKickPulseTimeMs = 30;
// A gun or cannon motor is typically 12 V on a 48 V driver rail: a quarter of full power.
inline constexpr int kMotorPower = 64;
// The flipper power winding: cut by its end-of-stroke switch, with 40 ms as the backstop for a
// contact that never closes (WPC's own 30 to 40 ms, clear of the 15 to 30 ms stroke).
inline constexpr int kFlipperPower = 255;
inline constexpr int kFlipperPowerMaxPulseTimeMs = 40;
// The flipper hold winding: full power and no bound, declared as a hold winding instead.
inline constexpr int kFlipperHold = 255;

// The drive power of a coil of the class and device type (a motor whatever its class).
[[nodiscard]] int powerFor(std::string_view coilClass, std::string_view type);

} // namespace ppucconfig::wizard
