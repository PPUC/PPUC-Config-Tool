# Spielfeld

`Maschine -> Spielfeld` zeigt, wo die Geräte auf dem Spielfeld sind: ein Bild davon, mit
einem Punkt für jeden Schalter, jede Lampe oder Spule, die eine Position hat. Auf Positionen
können später ein Schaltertest, eine Folie oder jemand, der ein Teil sucht, zeigen. Es sind
Spielfeld-Positionen, wie config-tool sie geführt hat: von 0 bis 1 quer über das Spielfeld und
vom Flipper-Ende (0) bis zum oberen Bogen (1).

## Bilder

Die Lagepläne aus der Anleitung (Schalter, Lampen, Spulen) oder ein Foto des Spielfelds.
`Bild hinzufügen...` fügt eines zum Projekt hinzu. Sie werden in der Projektdatei gespeichert
(`project/media/locations/`), nicht im Spielordner, den ppuc ausführt. Ein aus config-tool
importiertes Spiel bringt seine Lagepläne für Schalter, Lampen und Spulen mit.

`Zeigen` wählt aus, was platziert wird: Schalter (mit Matrix-Schaltern), Lampen und Flasher
(LEDs, Matrix-Lampen, Lampen-Ausgänge), Spulen und Motoren, oder alles. Das Bild folgt: der
Lageplan der Schalter für Schalter, der der Lampen für Lampen, der der Spulen für Spulen, wenn
das Projekt sie hat.

## Ecken

Ein Lageplan aus einer Anleitung ist mehr als das Spielfeld: Ränder, ein Titel, eine Legende,
manchmal ein seitlich gedrehter Scan. `Ecken setzen...` verlangt vier Klicks ins Bild: die Ecke
des Spielfelds neben dem linken Flipper, neben dem rechten Flipper, ganz rechts und ganz links am
oberen Bogen. Positionen werden dann dort gezeichnet, wo sie auf der Seite sind, und ein Klick
platziert ein Gerät an der Spielfeld-Position darunter. Ein Bild ohne Ecken gilt selbst als
Spielfeld, Flipper unten. Der Assistent und der Import aus config-tool bringen die Ecken mit den
Bildern mit.

## Platzieren

- Wähle links in der Liste ein Gerät (grau: noch nicht platziert) und klicke ins Bild, wo es
  ist. Das nächste nicht platzierte Gerät wird ausgewählt, so wird eine Reihe davon Klick für
  Klick platziert.
- Ziehe einen Punkt, um ihn zu verschieben.
- Klicke einen Punkt an, um sein Gerät in der Liste auszuwählen; doppelklicke ihn, um das
  Formular des Geräts zu öffnen.
- Rechtsklicke einen Punkt, um das Gerät vom Spielfeld zu nehmen.
- Vergrößere das Bild, um eine gescannte Seite zu lesen: Cmd/Strg mit dem Mausrad oder zwei
  Finger auf dem Trackpad vergrößern dort, wo der Zeiger ist, bis 800 %; `+` und `−` neben dem
  Bild vergrößern um seine Mitte, `Einpassen` zeigt es wieder ganz. Vergrößert verschiebt das
  Mausrad oder ein Ziehen mit der mittleren Maustaste das Bild. Die Punkte behalten ihre Größe, so
  wird ein Gerät so genau platziert, wie der Scan es zulässt.

Jedes Platzieren ist ein Schritt für `Bearbeiten -> Rückgängig`. In `Übersichten` zeigt die Spalte
`Spielfeld` die Position eines Geräts.

## Dokumente

`Maschine -> Handbuch und Quellen` bewahrt das Originalhandbuch, die Regelblätter und Tipps und
die weiteren Dokumente im Projekt auf (`project/media/manuals/`) ([Maschine](04-machine.md),
Handbuch und Quellen). Wie die Bilder kommen sie nie in den Spielordner oder einen Export. Ein aus
config-tool importiertes Spiel bringt seine Handbücher mit.
