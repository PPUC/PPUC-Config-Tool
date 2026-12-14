#pragma once

#include <QString>
#include <QStringList>

#include <string>
#include <vector>

#include "text/Message.h"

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
// Numbers in the files are written and read with a decimal point, whatever the system's language.
// Qt's application object takes the C library's locale from the system on Linux (a German desktop:
// a decimal comma); the core formats and parses numbers with snprintf and strtod. Right after the
// application object is made.
void keepNumbersInTheCLocale();

// A text of the core (text/Message.h) in the language of the user interface: its pattern looked
// up in the context "ppucconfig::core" (English where there is no translation), its arguments
// translated the same way unless they are data, then filled in, in one pass.
[[nodiscard]] QString translated(const text::Message& message);
[[nodiscard]] QStringList translated(const std::vector<text::Message>& messages);
// The message translated; `english` as it is where the message is empty (a text the window made
// itself, already translated).
[[nodiscard]] QString translated(const text::Message& message, const std::string& english);

} // namespace ppucconfig::app
