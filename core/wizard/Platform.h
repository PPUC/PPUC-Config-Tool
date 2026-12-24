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
// What the manual's tables may call the last WPC generation: its outputs 37-40 differ from the
// other WPC games' (auxDriverNumber()). Known to the wizard only.
inline constexpr const char* kWpc95 = "WPC-95";
// The platform a project of the game gets: "WPC" for WPC-95, others as they are.
[[nodiscard]] std::string_view projectPlatform(std::string_view platform);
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
// The flipper channel (a position of flipperPositions()) that drives the flipper whose power
// winding the manual numbers so. The channel is the driver's: Road Show's upper left flipper is
// on WPC's upper right channel (33/34). Nothing when the number is no flipper power winding.
[[nodiscard]] std::optional<std::string> flipperChannelOf(std::string_view platform,
                                                          int manualPowerCoil);

// What the platform fixes for every machine: the solenoid the ROM drives while a game is on,
// and the coin door's closed switch. 0 when the platform has none or is unknown.
struct MachineNumbers {
    int gameOnSolenoid = 0;
    int coinDoorClosedSwitch = 0;
};
[[nodiscard]] MachineNumbers machineNumbers(std::string_view platform);

// The number PinMAME drives a flipper winding on, given the manual's (WPC prints the lower
// flippers as 29-32 and PinMAME drives them as 45-48). A number the platform does not move is
// returned as it is.
[[nodiscard]] int flipperCoilNumber(std::string_view platform, int manualNumber);

// The number PinMAME drives an output of an auxiliary driver board on, given the manual's. WPC's
// 8-driver board (Demolition Man, Indiana Jones, Road Show, STTNG, Twilight Zone) is C37-C44 in
// the manual and solenoids 51-58 in PinMAME, so in the ROM's VPX tables and the rules too. PPUC
// has no such board: its outputs, mostly flashers, become LEDs or PWM outputs on the io-boards,
// keyed by PinMAME's number. WPC-95's own outputs C37-C40 are 41-44. A number the platform does
// not move is returned as it is.
[[nodiscard]] int auxDriverNumber(std::string_view platform, int manualNumber);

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

// A coil the ROM holds (a diverter, a gate, a lock-up pin): full power this long, then a quarter
// of it, bounded. Cautious values, to be tuned on the machine: WPC holds its diverters at about a
// quarter after up to 200 ms, for up to about two seconds.
inline constexpr int kHeldKickMs = 50;
inline constexpr int kHeldHoldPower = 64;
inline constexpr int kHeldMaxPulseTimeMs = 2000;
// The coil rail a power is a fraction of.
inline constexpr int kCoilRailVolts = 48;

// The drive power of a coil of the class and device type (a motor whatever its class).
[[nodiscard]] int powerFor(std::string_view coilClass, std::string_view type);
// The power of a motor of the voltage on the coil rail; never above full.
[[nodiscard]] int motorPowerFor(int volts);

} // namespace ppucconfig::wizard
