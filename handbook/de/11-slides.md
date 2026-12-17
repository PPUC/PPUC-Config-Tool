# Folien

Wenn im Attract-Modus eine Weile niemand die Maschine berührt hat (`[Attract] SlidesIdleMs`,
standardmäßig eine Minute), zeigt ppuc die Folien des Spiels auf dem Backglass-Bildschirm: ein
Foto des Spielfelds mit markierten Zielen und ein, zwei Zeilen dazu, was sie tun. Jeder Schalter
beendet sie.

Die Folien stehen unter `Folien` im Baum, in ihrer Reihenfolge. Rechtsklicke `Folien` (oder das
Spiel), um eine hinzuzufügen; `Maschine -> Übersichten -> Folien` listet alle auf.

## Eine Folie

- **Titel**: die Überschrift.
- **Reihenfolge**: Folien werden von der niedrigsten Reihenfolge an gezeigt.
- **Text**: die Worte, wenn nötig über mehrere Zeilen.
- **Angezeigt für (ms)**: wie lange sie stehen bleibt; nicht gesetzt, ppucs
  `[Attract] SlideDurationMs`.
- **Aktiv**: Aus, bleibt die Folie im Projekt, wird aber nicht gezeigt, wie eine
  unveröffentlichte Folie in config-tool. Ein Satz für eine Show, danach ausgeschaltet.
- **Varianten**: die Spiele, deren Attract-Modus sie zeigt; keine angehakt, alle. Ein Custom Game
  erklärt seine eigenen Regeln auf eigenen Folien.
- **Bild**: eines der Folienbilder des Spiels, oder keines für eine Folie nur mit Worten.
  Mehrere Folien können ein Bild teilen, jede mit eigenen Markierungen: ein Foto des Spielfelds,
  auf jeder Folie anders markiert. `Bild hinzufügen...` fügt eine Datei als neues Bild hinzu und
  gibt es der Folie.

Eine Folie braucht ein Bild oder Worte; eine mit keinem von beiden ist eine Warnung, und ppuc
würde sie auslassen.

## Markierungen

Auf dem Bild unter den Feldern:

- **Klicke** ins Bild, um ein Ziel zu markieren: ein nummerierter Ring, die nächste Nummer.
- **Ziehe** eine Markierung, um sie zu verschieben.
- **Ziehe den Punkt** am Anfang eines Pfeils, um Richtung und Länge zu ändern: zeichne den Weg,
  den eine Kugel zum Ziel nimmt. (Alt-Ziehen von der Markierung tut dasselbe.)
- **Rechtsklicke** eine Markierung für ihre Nummer (0 für keine), die Seite, von der ihr Pfeil
  kommt (links, rechts, oben, unten und die vier Diagonalen) statt eines gezeichneten Anfangs,
  oder um sie zu löschen.

Positionen laufen von 0 bis 1 über das Bild, so bleiben sie auf jedem Bildschirm auf den Zielen.

## Musik-Credits

Die Credits der Musik des Spiels (die Seite `Medien` seiner Variante) werden am Ende als Folien
angehängt, zwei Tracks pro Folie, wie config-tool es gemacht hat. Sie sind keine Folien im Baum:
Bearbeite die Credits bei der Musik, und ein entfernter Track nimmt seinen Credit mit.

## Aus config-tool

Ein aus config-tool importiertes Spiel behält jede Folie, veröffentlicht oder nicht (eine
unveröffentlichte ist eine deaktivierte Folie), mit ihren Markierungen; jedes Foto wird einmal
nach `slides/` geschrieben, egal wie viele Folien es verwenden. Der Spielordner, den ppuc
ausführt, bekommt `slides/slides.yaml` und die Bilder.
