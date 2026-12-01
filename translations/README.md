# Translations

The user interface is translated with Qt Linguist, as ColorizingDMD's is. Each language has one
file here, `configtool_<language>.ts`; the build compiles them into the widgets library under
`:/i18n` (see `app/CMakeLists.txt` and `app/Translations.cpp`). `Language` in the menu bar
chooses the language, by default the operating system's; it changes at the next start. Qt's own
texts (standard buttons, file dialogs) come from Qt's `qtbase_<language>.qm`, built in when the
Qt of the build has it.

## Workflow

1. New or changed texts in the sources: run lupdate through the build,

       cmake --build build --target update_translations

   It adds new texts to every `.ts` file as unfinished.
2. Translate with Qt Linguist (`linguist translations/configtool_de.ts`) or in a text editor,
   and mark each finished text as done (remove `type="unfinished"`).
3. Build: the translations are compiled in.

In the sources, texts shown to the user are wrapped in `tr()`, or `QT_TRANSLATE_NOOP` with the
class's full context (`"ppucconfig::app::ComponentEditor"`, the context `tr()` looks them up in).
Keys, file names, Lua and log output stay untranslated. What the core writes (the checks'
issues, undo labels, the wizard's notes, the `ppuc.ini` descriptions) is English: the core has
no Qt.

A new language: add its `.ts` file to `qt_add_translations` in `app/CMakeLists.txt`, its code to
`availableLanguages()` in `app/Translations.cpp`, and Qt's own `qtbase_<language>.qm` to the list
in `app/CMakeLists.txt`.

## Glossary

Pinball terms the community uses in English stay English (Board, Flipper, Translite, ROM, GI,
Slingshot, Jet, Tilt, Ball Save, Attract).

| English | Deutsch |
| --- | --- |
| switch | Schalter |
| output | Ausgang |
| coil | Spule |
| LED string | LED-String |
| rule | Regel |
| slide | Folie |
| playfield | Spielfeld |
| game folder | Spielordner |
| issues | Meldungen |
| table | Tabelle |
| connector | Anschluss |
| hold winding | Haltewicklung |
