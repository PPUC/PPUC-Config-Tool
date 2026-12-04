# Übersichten und Farben

## Übersichten

`Übersichten` im Baum listet jede Art von Teil auf, die das Spiel hat, mit ihrer Anzahl: unter
`Maschine` `Schalter (58)`, `Ausgänge (17)`, `LEDs (240)`, unter `Varianten` `Regeln` und
`DIP-Schalter`. Wähle eine, um alle Teile dieser Art in einer
Tabelle zu sehen, eine Spalte pro Feld. Klick auf den Kopf einer Spalte, um nach ihr zu sortieren;
zieh einen Kopf, um die Spalte zu verschieben.

- **Eine Zelle:** Doppelklicke sie, oder markiere sie und tippe oder drück F2. Eine Liste (ein
  Board, eine Auswahl) wird gesetzt, sobald etwas gewählt ist; eine Zahl oder ein Text, wenn du
  Return drückst oder zu einer anderen Zelle wechselst.
- **Viele Zeilen auf einmal:** Markiere die Zeilen (Shift-Klick, Cmd/Ctrl-Klick oder Ziehen),
  dann
  - Rechtsklick auf eine Zelle und wähle `<Feld> der N Markierten setzen...`. Der Dialog beginnt
    mit dem Wert der ersten markierten Zeile; OK setzt, was er zeigt, in allen markierten Zeilen;
  - oder bearbeite eine Zelle einer der markierten Zeilen: Was du dort setzt, wird in allen
    gesetzt. Ein Kontrollkästchen einer markierten Zeile funktioniert genauso.
- **Duplizieren**, **Kopieren**, **Einfügen** (Rechtsklick): Kopien der markierten Teile mit dem,
  was zu ihnen gehört (die Effekte eines Ausgangs, die Geräte eines Boards), jede mit der nächsten
  freien Nummer und, auf einem Board, dem nächsten freien Anschluss; siehe
  [Bearbeiten](03-editing.md).
- **Umnummerieren...** (Rechtsklick): nummeriert die markierten Zeilen ab einer ersten Nummer, in
  Schritten, die du wählst, in der Reihenfolge, in der die Tabelle sie zeigt. Sortiere die Tabelle
  vorher, um die Reihenfolge zu wählen.
- **Löschen** (Rechtsklick oder die Entf-Taste): die markierten Teile mit dem, was zu ihnen
  gehört.
- **Im Formular öffnen** (Rechtsklick, oder Doppelklick auf eine Zelle, die hier nicht bearbeitet
  werden kann): der Teil in seinem Formular. Listen von Schaltern (die Stopp-Schalter eines
  Ausgangs) bearbeitest du dort.

- **Positionen verschieben...** (LEDs, Rechtsklick): verschiebt die markierten LEDs entlang ihres
  Strings, um so viele Positionen, wie du angibst: wenn ein String an seinem Anfang ein paar LEDs
  mehr bekommen hat.
- **LED-Sorten zählen...** (LEDs, Rechtsklick): wie viele LEDs jeder Sorte die markierten Zeilen
  haben, oder alle LEDs des Spiels, wenn eine oder keine Zeile markiert ist: was du kaufen musst.

Jedes davon ist ein Schritt für `Bearbeiten -> Rückgängig`, egal wie viele Teile es geändert hat.
Zeilen mit einem Fehler sind rot; ihre Meldung ist der Tooltip der ersten Zelle.

## Farben

Die Farbe einer LED wird als Farbfeld neben ihrem Text gezeigt, im Formular, in der Tabelle der
LEDs und im Baum. Tippe die Farbe als `RRGGBB` (oder `WWRRGGBB` bei einem String mit Weißkanal),
oder klick auf das Farbfeld (in einer Tabelle: Doppelklick auf die Zelle) für eine Farbauswahl. Die
eigenen Farben der Auswahl sind die Farben, die die LEDs des Spiels schon verwenden, die
häufigsten zuerst, damit dasselbe Rot dasselbe Rot bleibt. Eine Farbe zu wählen lässt den
Weißkanal einer LED, wie er war.

Um vielen LEDs eine Farbe zu geben, markiere sie in der Tabelle der LEDs, Rechtsklick auf die
Farbzelle und wähle `Farbe der N Markierten setzen...`.
