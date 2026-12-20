# Virtuelle Maschine

`Ausführen -> Virtuelle Maschine...` lässt die Maschine ohne Kabinett laufen. Ihre Boards laufen
im Board-Simulator von io-boards mit ihrer echten Firmware, und ppuc-pinmame spielt darauf wie in
der Maschine.

Du siehst, was passiert, und kannst Schalter drücken, bevor irgendetwas verkabelt ist.

## Was sie braucht

- **ppuc-pinmame**, wie für `Ausführen -> Mit ppuc-pinmame spielen...` (Einstellungen, unter
  Ausführen).
- **Den Board-Simulator**, `ppuc-io-sim`. Er wird neben ppuc-pinmame gefunden, in dessen Ordner
  `sim/` oder im PATH. ppucs `build.sh` baut ihn, die `sim/build.sh` von io-boards auch.
- **Eine libppuc mit dem Transport des Simulators** in ppuc-pinmame (libppuc 538bfdf oder
  neuer). Ohne sie zeigt das Protokoll laufende Boards, aber ppuc-pinmame erreicht den Bus nie.

## Einen Lauf starten

1. Den **Modus** wählen:
   - **Prüfstand**: ein Schalter-, Spulen-, Lampen-, Flasher- oder LED-Strang-Test der Maschine.
   - **Lua-Spiel**: eines der eigenen Spiele des Projekts.
   - **Original-ROM**: eine Variante, die das ROM spielt.
2. Die Variante wählen, beim Prüfstand auch den Test.
3. `Start`. Die Variante wird in ihren Laufordner geschrieben, der Simulator startet seine
   Boards, und ppuc-pinmame konfiguriert sie.

Ein ROM braucht etwa 20 Sekunden zum Booten, bevor sich seine Lampen bewegen.

**Die Variante ist die gezeigte Maschine.** Alle drei Tabs folgen der gewählten Variante:

- ihr eigenes Spielfeldbild, sonst das der Maschine
- ihre Geräte und deren Nummern
- ihre Verkabelung

Während eines Laufs lässt sich die Variante nicht wechseln: erst den Lauf beenden.

Die Münztür schließt das Tool, sobald ein Board ihren Schalter bedient, wie in einem Kabinett:
Der Hochvolt-Zweig der Boards braucht sie, auch ein Spulentest. Geöffnet wird sie, indem du den
Schalter auswählst und `Halten` klickst.

`Stopp` beendet den Lauf. Das Schließen des Fensters beendet ihn auch.

## Drei Ansichten eines Laufs

Die Reiter zeigen denselben Lauf. Was du in einem auswählst, ist in den anderen ausgewählt, und
die Leiste rechts sagt, was es ist, wo es verkabelt ist und was es gerade tut.

- **Spielfeld**: das Spielfeldbild mit jedem platzierten Schalter, jeder Spule, Lampe und LED.
  - Ein geschlossener Schalter ist blau, eine feuernde Spule orange, eine leuchtende Lampe
    bernsteinfarben, eine LED in ihrer Farbe.
  - Ein Klick auf einen Schalter drückt ihn, etwa so lange, wie eine Kugel darüber rollt.
  - Umschalt-Klick oder das Kontextmenü hält ihn geschlossen, bis du wieder klickst.
- **Verkabelung**: der Verkabelungsplan, darüber gezeichnet, was gerade aktiv ist, Draht für
  Draht.
  - Ein Klick wählt aus. Alt-Klick drückt einen Schalter, Alt-Umschalt-Klick hält ihn.
- **Zeitleiste**: was passiert ist, in der Reihenfolge des Simulators.
  - Eine Spur für die Schalter und eine je Board; ein Quadrat ist ein Schalter, ein Punkt ein
    Ausgang.
  - Eine Linie verbindet eine Ursache mit ihrer Wirkung. **Durchgezogen**: Das Board hat es
    selbst getan, etwa eine Schleuder, die ihr Fast-Switch auslöst, oder ein Puls, der endete.
    **Gestrichelt**: vermutlich über das Spiel, ein Ausgang, der kurz nach einem Schalter anging.
  - Die Tabelle darunter listet jedes Ereignis mit `seq`, Zeit, Board und Pin, Nummer und
    Ursache. Wählst du eines, listet die Leiste, was daraus folgte, mit den Millisekunden.
  - `Anhalten` hält die Zeitleiste zum Lesen an; die Maschine läuft weiter.

## Im Lauf gefunden

Was der Lauf findet, steht rechts und, solange das Fenster offen ist, als Warnung in der Liste
Meldungen:

- ein gedrückter Schalter, den kein Board bedient,
- ein Ausgang, der länger als eine Sekunde mit voller Leistung an bleibt (nichts begrenzt ihn,
  oder das Spiel hielt ihn),
- eine Einstellung, die ein Board ablehnte, ein Fehler, den ein Board meldete, ein Absturz der
  Firmware eines Boards,
- auf dem Bus verlorene Bytes,
- eine Spule, deren Fast-Switch ein Eingang eines anderen Boards ist: Sie löst nie aus.

## Was nicht die Maschine ist

Der Simulator führt den Code der Boards aus, nicht ihre Elektronik. Spulenstrom, Spannungsabfall
und Störungen auf dem Bus gibt es dort nicht. Eine Schleuder feuert im Attract-Modus nicht, wie in
der Maschine: Das Spiel schaltet die Fast-Switches der Boards erst mit einem Spiel ein.
