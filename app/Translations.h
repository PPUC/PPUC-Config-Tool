#pragma once

#include <QString>
#include <QStringList>

namespace ppucconfig::app {

// The languages of the user interface, after ColorizingDMD's: translations/configtool_<code>.ts,
// compiled into the widgets library under :/i18n. The language chosen in Settings -> Language,
// else the first of the system's that there is, else English.

[[nodiscard]] QStringList availableLanguages();
// The language's own name: "Deutsch".
[[nodiscard]] QString languageName(const QString& language);
// The language chosen; empty for the system's.
[[nodiscard]] QString loadLanguage();
void saveLanguage(const QString& language);
// Installs the language's translations, and Qt's own of it; before any window is made.
void installTranslations();
// The language in use: "en", "de".
[[nodiscard]] QString currentLanguage();

} // namespace ppucconfig::app
