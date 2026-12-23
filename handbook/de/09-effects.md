# Effekte

Ein Effekt ist etwas, das ein Board von selbst abspielt: eine Spule oder Lampe an einem Ausgang,
die in einem Muster pulst (der Effekt eines Ausgangs), oder ein Muster, das über einen
LED-String läuft (ein LED-Effekt). Füge einen hinzu, indem du einen Ausgang oder einen
LED-String im Baum rechtsklickst; `Übersichten -> Ausgangs-Effekte` und `Übersichten -> LED-Effekte`
listen alle auf.

## Was einen Effekt startet

- **Regeln:** Jeder Effekt hat einen Maschinennamen; eine Regel startet ihn mit
  `ppuc.effectTrigger("name", value)`.
- **Das Board selbst**, ohne auf den Host zu warten: `Ausgelöst durch` einen Schalter oder eine
  Lampe, `Auslöser-Nummer` (die Nummer des Schalters oder der Lampe) und
  `Auslösen, wenn es wechselt auf` (1, wenn er schließt oder sie leuchtet, 0, wenn er öffnet oder
  sie ausgeht). Alle drei oder keines: Ein Effekt mit nur einigen davon ist ein Fehler, weil
  libppuc ihn ablehnt.

## LED-Effekte

- **Effekt:** das Muster, nach Namen (`comet`, `breath`, `fire_flicker`, ...), wie libppuc sie
  kennt; geschrieben wird die Nummer dahinter. Der Effekt eines Ausgangs bietet `sine`,
  `ramp_down_stop` und `impulse`.
- **Farben:** eine bis drei, jede mit einer Farbauswahl; lass die anderen leer. Ein LED-Effekt
  ohne Farbe ist ein Fehler.
- **Segment:** die Nummer des Segments des Strings, auf dem er läuft (siehe unten); 0 auf einem
  String ohne Segmente.
- **Gamma-Korrektur**, **Ausblendrate** (0-7) und **Größe** (0-3) verfeinern manche Muster;
  nicht gesetzt, gilt der eigene Wert des Musters.

## LED-Strings an der PPUC/CPU

Die PPUC/CPU hat vier eigene LED-Anschlüsse, gedacht für Speaker Lights. Sie arbeiten mit
LED-Panels daran und ohne, also auch in einer Maschine, die ihre DMD auf einem Monitor zeigt.

- **Erst den Bus-Master setzen:** `RS485-Bus-Master` auf der Seite `Verkabelung` der Maschine auf
  `PPUC/CPU`. Dann steht `PPUC/CPU` im Baum unter `Boards`.
- **Einen String hinzufügen:** Rechtsklick auf `PPUC/CPU`, `LED-String hinzufügen`. Ein String eines
  Boards lässt sich in seinem Formular dorthin umziehen: `Board` bietet die PPUC/CPU an, und der
  Anschluss zieht mit um.
- **Anschluss:** 1 bis 4, je ein String.
- **Anzahl LEDs:** muss gesetzt sein. Ein langer String braucht ein eigenes Netzteil, dessen Masse
  mit der PPUC/CPU verbunden ist.
- **Segmente und Effekte** wie an einem Board, mit bis zu zehn Segmenten. Dort startet ppuc die
  Effekte, durch Regeln oder dieselben Schalter und Lampen.
- **Keine einzelnen Lampen, Flasher oder GI:** Setze diese LEDs auf ein I/O-Board. Für eine einzelne
  Lampe lege ein Segment aus einer LED an, mit einem Effekt `static`, den die Lampe auslöst.

Was die Maschine dafür braucht:

- **Die Firmware mit Speaker Lights** auf dem Display-Prozessor der PPUC/CPU, 6.1.5 oder neuer. Ihr
  Dateiname enthält `_sl`. Mit einer älteren oder einer ohne `_sl` bleiben die Strings dunkel, und
  nichts meldet es.
- **Ihr Update unter zedmdos:** Auf der Boot-Partition der Karte liegen die Dateien in
  `ppucdmd-firmwares`, ein Ordner je Panel-Größe. Kopiere die passende, zum Beispiel
  `update_128x32_sl_v6.1.5.hex`, nach `pico_update` und schalte die Maschine ein. Ohne Panels nimm
  `128x32_sl`. Eine geflashte Datei liegt danach in `pico_update/installed`; ging es schief, endet
  sie auf `.fail` oder `.nodetect`.
- **Ohne Panels** bleibt `Enabled` auf der Display-Seite `ZeDMD über SPI` aus. ppuc öffnet die Verbindung
  für die LEDs selbst. Breite und Höhe dort müssen die sein, für die die Firmware gemacht ist.
- **ppuc zeigt die Displays selbst.** Ist ein DMD-Server eingeschaltet, bleiben die Strings dunkel;
  ppuc sagt es beim Start.
- **Die Speaker Lights einer Kolorierung** nutzen die Anschlüsse, an denen das Spiel keinen String
  hat.

Die virtuelle Maschine zeigt diese Strings nicht.

## Die Vorschau

Die Seite eines LED-Effekts spielt ihn über seinen Feldern ab, und `Übersichten -> LED-Effekte`
spielt den der aktuellen Zeile unter der Tabelle: eine Reihe LEDs über das ganze Fenster, so
viele, wie das Segment des Effekts hat, ohne Segment die Anzahl LEDs des ganzen Strings. Sie
läuft mit WS2812FX, der Bibliothek, die io-boards ausführt, in der Version, mit der io-boards
gebaut wird, mit Muster, Farben, Geschwindigkeit, Reverse, Gamma, Fade-Rate und Größe des
Effekts, so wie libppuc sie sendet: Was du siehst, tut der String. Sie folgt jeder Änderung
sofort. Ein Effekt mit Dauer läuft so lange, bleibt einen Moment dunkel und beginnt von vorn. Die
Helligkeit des Strings bleibt außen vor: Die Vorschau zeigt volle Helligkeit.

## Segmente eines LED-Strings

Bei einem LED-String teilt `Segmente` ihn in Teile, auf denen ein Effekt allein läuft, jedes mit
einer Nummer und seiner ersten und letzten LED-Position, gezählt ab 1: `1: 1-10, 2: 11-20`. Ein Segment
jenseits der LEDs des Strings oder eine doppelt verwendete Nummer ist ein Fehler; ein Effekt, der
ein Segment nennt, das der String nicht hat, ist eine Warnung.

Jede Position, die ein Segment abdeckt, bekommt eine **Segment-LED** unter dem String, wie
config-tool sie angelegt hat, damit auf dem String keine Lücke ist und jede eine Art bekommen
kann: "Playfield segment 1 LED 20". Sie kommen und gehen mit den Segmenten; eine eigene LED an
einer Position (eine Lampe, eine GI-LED) nimmt dort den Platz der Segment-LED ein. Segment-LEDs
werden nie in den Spielordner geschrieben: Die Segmente beschreiben sie dem Board.
