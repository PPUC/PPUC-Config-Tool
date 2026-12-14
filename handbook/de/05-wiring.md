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
