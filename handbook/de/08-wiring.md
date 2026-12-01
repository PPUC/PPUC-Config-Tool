# Verkabelung

`Datei -> Verkabelung (wiring.md)...` zeigt die Verkabelung der Maschine so, wie jemand sie
aufbaut: pro Board, was an welchen Anschluss kommt. `Speichern unter...` speichert sie als
`wiring.md`, eine Markdown-Datei zum Ausdrucken oder zum Ablegen neben den Unterlagen der
Maschine. Die Kommandozeile schreibt dasselbe:
`ppuc-config wiring <project> wiring.md`.

Sie wird aus `io-boards.yaml` geschrieben, so wie das Tool es erzeugt, und listet also genau die
Geräte, für die die Boards konfiguriert sind, nicht mehr und nicht weniger. Deaktivierte Geräte
stehen nicht darin.

- **Bus:** jedes Board mit seiner Adresse (der Board-Nummer) und dem einzustellenden
  Wahlschalter-Wert.
- **Pro Board:** sein Typ und seine Adresse; die Schalter, Ausgänge, LED-Strings und Matrizen
  darauf; und die Anschlüsse, die nichts belegt ("Free ports").
- **Anschlüsse**, nicht GPIOs: die Nummern, die auf das Board gedruckt sind (auf einem IO_16_8_1
  1-16 für die Eingänge, 17-24 für die Ausgänge, 25 für den LED-String). Ein Gerät an einem GPIO,
  für den das Board keinen Anschluss hat, wird als **not on a port of this board** markiert.
- **Matrizen:** welche Anschlüsse die Spalten und Zeilen führen, und für jeden Schalter und jede
  Lampe Spalte, Zeile und Position. Eine Position jenseits der Leitungen des Boards wird markiert.
- **LED-Strings:** die Position jeder LED auf dem String, ihre Nummer und ihre Rolle.
- **Kabelfarben:** Trage sie bei einem Schalter, einem Ausgang oder einem Matrix-Schalter ein
  (`Kabelfarben`, zwei Wörter, durch ein Komma getrennt: bei einem Schalter Eingang und Masse,
  bei einem Ausgang Treiber (-) und Versorgung (+), bei einem Matrix-Schalter Spalte und Zeile).
  Eine Tabelle bekommt Kabel-Spalten, sobald eines ihrer Geräte eine Farbe hat. Wähle in
  `Tabellen` viele Geräte aus, um ihnen ihre Farben auf einmal zu geben.

Ein Board ohne Typ wird als IO_16_8_1 angezeigt, so wie libppuc es liest, und sagt das auch.
