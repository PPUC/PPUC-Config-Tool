# Verkabelung

`Datei -> Verkabelung (wiring.md)...` zeigt die Verkabelung der Maschine so, wie jemand sie
aufbaut: pro Board, was an welchen Anschluss kommt. `Speichern unter...` speichert sie als
`wiring.md`, eine Markdown-Datei zum Ausdrucken oder zum Ablegen neben den Unterlagen der
Maschine. Die Kommandozeile schreibt dasselbe:
`ppuc-config wiring <project> wiring.md`.

Sie wird aus `io-boards.yaml` geschrieben, so wie das Tool es erzeugt, und listet also genau die
Geräte, für die die Boards konfiguriert sind, nicht mehr und nicht weniger. Deaktivierte Geräte
stehen nicht darin.

- **Bus:** jedes Board mit seiner Adresse, der Board-Nummer.
- **Pro Board:** sein Typ und seine Adresse, mit dem DIP-Schalter ADDRESS, wie er stehen muss
  (Schalter 1 bis 4, ON oder OFF; siehe [Bearbeiten](03-editing.md)), oder warum sich die
  Nummer nicht einstellen lässt; die Schalter, Ausgänge, LED-Strings und Matrizen
  darauf; und die Anschlüsse, die nichts belegt ("Free ports").
- **Anschlüsse**, nicht GPIOs: die Nummern, die auf das Board gedruckt sind (auf einem IO_16_8_1
  1-16 für die Eingänge, 17-24 für die Ausgänge, 25 für den LED-String). Ein Gerät an einem GPIO,
  für den das Board keinen Anschluss hat, wird als **not on a port of this board** markiert.
- **Matrizen:** welche Anschlüsse die Spalten und Zeilen führen, und für jeden Schalter und jede
  Lampe Spalte, Zeile und Position. Eine Position jenseits der Leitungen des Boards wird markiert.
- **Das Timing der Matrix eines IO_16_8_1:** an der Schaltermatrix `Strobe-Zeit (µs)` und
  `Leseverzögerung (µs)` (Expertenfelder).
  - **Strobe-Zeit**: wie lange jede Spalte angesteuert wird, 20 bis 5000 µs. Leer: 250 µs.
  - **Leseverzögerung**: wann im Strobe die Zeilen gelesen werden, höchstens drei Viertel davon.
    Leer: 100 µs.
  - Ein Durchlauf von vier Spalten dauert fünf Strobes, und ein Schalter wird nach zwei gleichen
    Durchläufen gemeldet: mit den Vorgaben 2,5 ms.
  - Längere Werte helfen bei langer oder träger Matrix-Verkabelung. Firmware vor 0.5.13 strobt
    160 ns und ignoriert sie; ein IO_16x8_matrix hat einen eigenen Takt und lehnt sie ab.
- **LED-Strings:** jede Position des Strings, gezählt ab 1, so viele wie seine `Anzahl LEDs`: die LED
  dort mit Nummer und Rolle, `segment <n>`, wo nur ein Segment sie abdeckt, oder `not used`. Auch
  freie Positionen stehen darin, so ist die Tabelle der String, wie er verkabelt ist.
- **Kabelfarben:** Trage sie bei einem Schalter, einem Ausgang oder einem Matrix-Schalter ein,
  jedes Kabel in einem eigenen Feld: bei einem Schalter `Kabel zum Eingang` und `Kabel zur
  Masse`, bei einem Ausgang `Kabel zur Versorgung (+)` (die Versorgungsseite, wo die Diode einer
  Spule ihren Ring hat) und `Kabel zur Masse (Treiber)` (die DRIVE WIRE einer WPC-Anleitung), bei
  einem Matrix-Schalter `Kabel zur Zeile` und `Kabel zur Spalte`; so wie die Anleitung sie
  schreibt, Grundfarbe zuerst (Gry-Yel). Es sind die Kabelfarben 1 und 2 von config-tool. Eine
  Tabelle bekommt Kabel-Spalten, sobald eines ihrer Geräte eine Farbe hat. Wähle in `Übersichten`
  viele Geräte aus, um ihnen ihre Farben auf einmal zu geben (die Spalte nimmt beide, durch ein
  Komma getrennt).

Ein Board ohne Typ wird als IO_16_8_1 angezeigt, so wie libppuc es liest, und sagt das auch.

## Der RS485-Bus

Die Boards hängen an einem RS485-Kabel, eines nach dem anderen. Welche Jumper die Enden des
Busses schließen, sagt das Tool, sobald es die Reihenfolge des Kabels kennt und weiß, was den Bus
beginnt. Das sind nur Felder des Projekts; der Spielordner und ppuc wissen nichts davon.

- **Bus-Master:** auf dieser Seite, `RS485-Bus-Master`. Die **PPUC/CPU** beginnt den Bus immer
  und hat alle drei Widerstände an Bord: den 120-Ohm-Abschluss und die beiden Bias-Widerstände.
  Ein **USB-RS485-Adapter** hat höchstens einen davon; welchen, sagt `Widerstände am
  USB-Adapter`.
- **Bus-Master eingebaut:** wo der Master sitzt: unter dem Spielfeld, im Cabinet unten, in der
  Backbox oder außerhalb der Maschine (ein Adapter an einem PC). Ihn auf der Spielfeld-Seite zu
  platzieren, setzt das ebenfalls.
- **Platz am RS485-Bus:** im Formular jedes Boards, 1 für das erste Board nach dem Master, in
  der Reihenfolge des Kabels. Das ist nicht die Nummer des Boards: Die Nummer ist seine Adresse,
  der Platz ist, wo das Kabel hingeht.
- **Eingebaut:** im Formular jedes Boards, unter dem Spielfeld, im Cabinet unten oder in der
  Backbox. Jedes Board und der Bus-Master lassen sich auf der Spielfeld-Seite unter `Boards, von
  unten` dort platzieren, wo sie sitzen ([Spielfeld](06-playfield.md)).

Das Formular eines Boards zeigt seine Hardware, verlinkt mit ihrem Repository, mit der Größe der
Platine. Darunter, und für alle Boards zusammen hier über der Verkabelung, sagt das Tool, was zu
setzen ist:

- **Das letzte Board** schließt den Bus ab: seinen Abschluss-Jumper schließen. Die anderen lassen
  ihren offen.
- **Ein USB-Adapter ohne Abschluss:** Das erste Board schließt auch den Anfang ab; das Kabel vom
  Adapter zu ihm kurz halten.
- **Ein USB-Adapter ohne Bias:** Ein IO_16_8_1 spannt den Bus vor, das erste daran; jedes andere
  Board lässt seine Bias-Jumper offen. Ohne IO_16_8_1 am Bus muss der Adapter ihn vorspannen.

| Board | Abschluss (120 Ohm) | Bias | Platine |
|---|---|---|---|
| IO_16_8_1 | JP2 | JP1 und JP3 | 100 × 100 mm |
| IO_16x8_matrix | JP1 | keiner | 97,6 × 67,3 mm |
| Out_8x10 | JP1 | keiner | 97,6 × 67,3 mm |
| Opto_16 | JP1 | keiner | 99,7 × 67,3 mm |

Jumper und Größen stammen aus den KiCad-Dateien der Boards auf github.com/PPUC (der Umriss auf
Edge.Cuts; die Klemmenblöcke stehen ein wenig darüber).

## Der Verkabelungsplan

`Datei -> Verkabelungsplan...` oder `Verkabelungsplan...` auf dieser Seite zeichnet die
Verkabelung als Explosionszeichnung: jedes Board für sich, mit allem, was daran angeschlossen
ist. Er wird aus derselben `io-boards.yaml` gezeichnet wie `wiring.md`.

- **Erstes Blatt, die Übersicht:** der Bus-Master, die Boards in der Reihenfolge des Kabels am
  RS485-Bus (A, B und GND), dazu die 5-V-Logikversorgung mit 5 V und Masse jedes Boards. Jedes Board
  sagt, wo es eingebaut ist, wie sein ADDRESS-Schalter steht und welche Jumper zu schließen sind.
- **Dann ein Blatt pro Board:** jeder Anschluss von oben nach unten, mit dem, was daran hängt.
  Ein freier sagt `free`. Virtuelle Boards haben kein Blatt; da ist nichts zu verkabeln.
- **Schalter** gehen vom Anschluss zum Schalter und vom Schalter auf eine **gemeinsame Masse**:
  eine einzige Schiene, die an GND des Boards beginnt. Kein Schalter hat ein eigenes
  Rückleitungskabel.
- **Spulen, Flasher, Motoren und Lampen an den Leistungsausgängen** haben **zwei eigene
  Kabel**, beide zurück zum Board: eines vom eigenen **+48V**-Anschluss des Ausgangs, eines vom
  Ausgang selbst (dem Treiber). Auf einem IO_16_8_1 liegt der +48V-Anschluss jedes Ausgangs
  direkt daneben (J11.3 und J11.4 für Anschluss 17, J9.5 und J9.6 für Anschluss 24); das Blatt
  nennt sie. Die Spulenspannung kommt an J11.1 (48 V in) und J11.2 (GND power) ins Board, nie an
  die Spulen.
- **Niemals brücken:** Versorgungs- und Rückleitungen der Spulen werden weder untereinander noch
  auf eine gemeinsame Schiene gebrückt. Das eigene Kabelpaar jeder Spule hält ihre Stromschleife
  klein und damit die Störungen (EMV). Deshalb hat die Zeichnung keine Versorgungsschiene. Ein
  Gerät an einem Eingang, der als Ausgang dient, hat keinen +48V-Anschluss am Board; sein
  Versorgungskabel ist zu seiner eigenen Einspeisung gezeichnet.
- **Matrizen** zeigen ihre Spalten- und Zeilenleitungen an den Anschlüssen und ein Raster mit
  jedem Schalter oder jeder Lampe in ihrem Feld.
- **LED-Strings** zeigen jede Position in der Reihenfolge, in der die Daten laufen, ab der ersten
  LED.
- **Die PPUC/CPU** hat ein eigenes Blatt, wenn LED-Strings daran hängen: ihre vier LED-Anschlüsse
  und die Strings ([Effekte](09-effects.md)). `wiring.md` hat dafür am Ende einen Abschnitt.

**Kabelfarben** werden in ihren Farben gezeichnet, die Grundfarbe mit der Kennfarbe als Streifen,
und über dem Kabel benannt: die Farben, die bei den Geräten eingetragen sind (siehe Kabelfarben
oben). Ein Kabel ohne Farbe ist eine graue gestrichelte Linie mit einer Lücke, `________`, zum
Hineinschreiben.

- **Ein Klick auf ein Kabel** trägt seine Farbe ein. Sie landet als Kabelfarbe beim Gerät und
  lässt sich wie jede andere Änderung rückgängig machen.
- **Ein Klick auf ein Gerät oder ein Board** öffnet es im Editor.
- Die obere Zeile zählt die Kabel, die noch keine Farbe haben.

Die Namen sind die der Anleitungen, abgekürzt oder ausgeschrieben (englisch): Blk, Brn, Red,
Org, Yel, Grn, Blu, Vio, Gry, Wht, Pnk, Tan.

**Varianten:** Gibt es mehrere, wähle oben die Variante. Die Zeichnung ist die Maschine mit dieser
Variante darüber, so wie ihre `io-boards.yaml` erzeugt wird.

**Zum Mitnehmen an die Maschine:**

- `Als PDF exportieren...` schreibt ein PDF mit einer Seite pro Blatt, jede Seite so groß wie ihr
  Blatt (A3 breit).
- `Als SVG exportieren...` schreibt alle Blätter in ein SVG.
- Die Kommandozeile schreibt das SVG auch:
  `ppuc-config wiring-diagram <project> wiring.svg [--variant TITLE|ID]`.
