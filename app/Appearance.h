#pragma once

namespace ppucconfig::app {

// Light or dark, or as the operating system has it (the default); after ColorizingDMD's
// Appearance.h. Chosen in Settings, stored in QSettings.
enum class Theme {
    System,
    Light,
    Dark,
};

[[nodiscard]] Theme loadTheme();
void saveTheme(Theme theme);

// Applies the theme to the running application. Qt asks the platform style for the color
// scheme; a platform that does not take the request (some Linux ones, the offscreen one) gets
// the Fusion style with a light or dark palette instead. Back to System, the application's own
// style and palette return.
void applyTheme(Theme theme);
// Whether the window shows a dark theme now, however it came about.
[[nodiscard]] bool isDarkThemeShown();

} // namespace ppucconfig::app
