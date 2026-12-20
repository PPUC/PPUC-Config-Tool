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

## Aus einem VPX-Tisch

`Aus VPX-Tisch...` übernimmt das Spielfeldbild und die Positionen der Geräte aus einem fertigen
Visual-Pinball-X-Tisch. Visual Pinball X packt den Tisch dafür aus (das unter
`Einstellungen -> Ausführen`).

- **Das Bild** deckt genau das Spielfeld des Tisches ab, Flipper unten, und braucht deshalb keine
  Ecken. Es ist höchstens 2048 Pixel hoch, ein PNG.
- **Wessen Bild:** Das der Maschine kommt in den Spielordner jeder Variante
  (`playfield/playfield.png`). Eine Variante mit eigener Grafik, ein eigenes Spiel auf demselben
  Spielfeld, bekommt stattdessen ihr eigenes, bei den Dateien der Variante. `Keins: nur
  Positionen` übernimmt nur die Positionen.
- **Die Seite einer Variante:** Unter jeder Variante ist `Spielfeld` dieselbe Seite, die zuerst
  das eigene Bild der Variante zeigt; `Aus VPX-Tisch...` übernimmt dort das Bild für diese
  Variante. Die Positionen bleiben die der Maschine, egal auf welcher Seite sie gesetzt werden.
- **Die Positionen** gehören der Maschine: ein Spielfeld, für jede Variante dasselbe. Sie kommen
  zuerst aus dem Skript des Tisches (`Set Lights(62) = l62`, ein `_Hit` eines Teils, das
  `Controller.Switch(15)` setzt oder Schalter 15 pulst, die Lichter, die ein `SolCallback(17)`
  einschaltet), dann aus den Namen der Teile (`l62`, `sw15`, `f17`, `sol3`). Ein Gerät aus
  mehreren Teilen liegt in ihrer Mitte.
- **Die Liste** zeigt jedes Gerät des Spiels, das der Tisch hat: wo es jetzt ist, wo der Tisch es
  hat und wie weit das auseinander ist. Eines, das weit von seiner jetzigen Position weg ist, ist
  nicht angehakt: Das ist öfter eine andere Lampe mit derselben Nummer (die LEDs der Jets an einer
  Lampe) oder eine falsche Zuordnung als ein verschobenes Gerät. `Alle anhaken` und `Keins
  anhaken` helfen bei einem Spiel, das schon von Hand platziert wurde.
- Unter der Liste: wie viele Geräte der Dialog platziert und anlegt, und die Lichter ohne
  Lampennummer (GI, Dekoration).
- **Der Reiter Anlegen** listet die Geräte des Tisches, zu denen das Spiel nichts dieser Art und
  Nummer hat. Jedes angehakte wird beim Übernehmen angelegt:
  - **Was es wird:** ein Schalter (in der Schaltermatrix, wenn das Spiel eine hat); eine Spule,
    ein Motor oder ein Shaker als Ausgang, nach seinem Namen; ein Flasher als Ausgang vom Typ
    flasher; eine Lampe in der Lampenmatrix, sonst als Ausgang vom Typ lamp.
  - **Sein Name:** aus dem Tisch, in der Liste änderbar. Der Callback einer Spule (`SolTrough`
    wird `Trough`), sonst der Name des Teils ohne Vorsilbe und Nummer, seine Wörter getrennt
    (`LeftSlingshot` wird `Left Slingshot`); eine Spule ohne Namen nach ihrem Teil
    (`Jet Bumper`); sonst `Switch 15`.
  - **Nummer und Position:** die des Tisches.
  - **Was du selbst setzt:** Board und Anschluss, bei einer Spule die Pulszeiten. Eine maximale
    Pulszeit wird nicht geraten. Die Liste der Meldungen sagt, was jedem noch fehlt (`is on no
    board`, `nothing bounds this coil`).
  - **Haken:** jede Zeile einzeln; `Schalter`, `Spulen`, `Flasher` und `Lampen` über der Liste
    haken eine Art auf einmal an oder ab.
- **Der Reiter GI** des Dialogs übernimmt die Grundbeleuchtung des Tisches für die GI-LEDs des
  Spiels (LEDs in der Rolle `GI`, ihre Nummer der GI-String).
  - **Die Strings des Tisches:** die Sammlungen, die sein Skript mit der WPC-GI-Nummer schaltet
    (`GiCallback2 = GetRef("UpdateGI")`, `Case 4: For Each xx In GIString1`). Sammlungen mit GI
    im Namen und `gi12`-Lichter in keiner Sammlung kommen ohne Nummer: ein Vorschlag.
  - **Der String des Spiels** für jeden: WPC-GI 4 ist GI-String 5, wie ppuc zählt. `Nicht
    übernehmen` lässt einen String aus.
  - **Die Lampen:** Eine Lampe und ihr Schein an einer Stelle sind eine Lampe. Ein Licht mit
    großer Reichweite ist eher ein Effekt und nicht angehakt; anhaken oder abhaken, wie der
    Tisch es braucht.
  - **Welche LED welche Lampe bekommt:** Eine schon platzierte LED die nächstgelegene, die anderen
    die übrigen in der Reihenfolge des Tisches. Die Reihenfolge ist ein Vorschlag: die Lampen
    unter `Zeigen -> GI` dorthin ziehen, wo sie sitzen.
  - Die GI-Lichter des Tisches platzieren nur die GI-LEDs des Spiels: LEDs eines LED-Strings
    werden hier nie hinzugefügt oder entfernt. Hat das Spiel für einen String keine GI-LEDs, sagt
    der Dialog das; `GI-Reihe hinzufügen...` an einem LED-String legt sie an
    ([Bearbeiten](03-editing.md)).

`Übernehmen` ist ein Schritt für `Bearbeiten -> Rückgängig`. Danach zeigt die Seite zuerst dieses
Bild.

## In den Tests von ppuc

Hat ein Spielordner ein Spielfeldbild, schreibt der Generator daneben
`playfield/playfield.yaml`: jeden aktiven Schalter, jede Lampe, jeden Flasher und jede Spule mit
einer Position. Die Schalter-, Spulen-, Lampen- und Flashertests von ppuc zeigen dann neben
ihrer Liste das Spielfeld, mit einem Punkt auf jedem Gerät: dem geschlossenen Schalter, der
gewählten Lampe oder der, bei der der Durchlauf gerade ist.

## Platzieren

Die Liste hat einen Eintrag je Nummer des Originalspiels: `Lampe 84 Left Jet 1`, `Flasher 21`,
`Schalter 15`. Leuchten mehrere LEDs für eine Nummer (für einen helleren Insert, oder eine Lampe
in fünf Jets), stehen sie darunter; das Platzieren des Eintrags platziert alle, und jede lässt
sich auch einzeln platzieren. Hinter einem Eintrag steht seine Zelle im Raster.

`Raster` legt ein Raster über das Spielfeld: Spalten A bis J von links, Zeilen 1 bis 22 vom
oberen Bogen. Eine Position lässt sich so mit ihrer Zelle benennen („Lampe 11 ist in C3“) und
mit dem Bild vergleichen.

Die Markierung eines Geräts, im Bild und daneben in der Liste, sagt, was es ist:

- **Lampe:** ein oranger Punkt.
- **Flasher:** ein heller Punkt in einem Ring (ein Ausgang vom Typ `flasher` oder eine LED mit der
  Rolle `flasher`).
- **Schalter:** ein blaues Quadrat.
- **Opto:** eine blaue Raute mit einem Strich darin: ein Schalter an einem `Opto_16`-Board oder
  ein Matrixschalter, in dessen Formular `Opto` angehakt ist. Die Schaltermatrix selbst sagt
  nicht, welche ihrer Schalter Optos sind; hake es dort nach der Schaltermatrix im Handbuch des
  Spiels an. Es bleibt im Projekt und wird nicht in den Spielordner geschrieben. Ein Projekt von
  vor dem Feld zeigt sie als Schalter.
- **Spule:** ein grünes Sechseck.

- Wähle links in der Liste ein Gerät (grau: noch nicht platziert) und klicke ins Bild, wo es
  ist. Das nächste nicht platzierte Gerät wird ausgewählt, so wird eine Reihe davon Klick für
  Klick platziert.
- Ziehe einen Punkt, um ihn zu verschieben.
- Klicke einen Punkt an, um sein Gerät in der Liste auszuwählen; doppelklicke ihn, um das
  Formular des Geräts zu öffnen.
- Rechtsklicke einen Punkt, um das Gerät vom Spielfeld zu nehmen.
- Vergrößere das Bild, um eine gescannte Seite zu lesen: Cmd/Strg mit dem Mausrad oder zwei
  Finger auf dem Trackpad zoomen dort, wo der Zeiger ist, von 25 % bis 800 %; `+` und `−` über
  dem Bild zoomen um seine Mitte, `Einpassen` passt das ganze Bild wieder ein, größer oder
  kleiner. Unter 100 % sitzt das Bild oben links. Vergrößert verschiebt das
  Mausrad oder ein Ziehen mit der mittleren Maustaste das Bild. Die Punkte wachsen mit dem Bild wie
  ein Insert, so wird ein Gerät so genau platziert, wie der Scan es zulässt.

Jedes Platzieren ist ein Schritt für `Bearbeiten -> Rückgängig`. In `Übersichten` zeigt die Spalte
`Spielfeld` die Position eines Geräts.

## GI

`Zeigen -> GI` zeigt die GI-LEDs, die Lampen der Grundbeleuchtung:

- **Die Liste:** ein Eintrag je GI-String (`GI-String 5 (WPC-GI 4)`), seine LEDs darunter.
- **Die Marker:** eine kleine Sonne je Lampe, in der Farbe ihres Strings, mit ihrem Platz im
  LED-String.
- **Platzieren:** einen String wählen und klicken: Seine nächste noch nicht platzierte Lampe
  kommt dorthin, und der String bleibt für die nächste gewählt. Eine gewählte Lampe kommt selbst
  dorthin. Ziehen verschiebt eine Lampe.

## Boards, von unten

`Zeigen -> Boards, von unten` dreht das Spielfeld um: Das Bild ist gespiegelt, so wie es
jemand sieht, der unter dem Spielfeld liegt, und die darunter eingebauten Boards sind in ihrer
Größe gezeichnet.

Jedes Board zeigt nur Nummern, damit Boards nebeneinander lesbar bleiben:

- **In der Mitte:** die Nummer des Boards (der Bus-Master: `CPU` oder `USB`).
- **Im blauen Kreis:** sein Platz am RS485-Bus.
- **Alles andere** (Name, Typ, Einbauort, Jumper) steht in der Liste und im Tooltip, wenn der
  Zeiger darauf ruht.

Rechts daneben steht eine einfache Skizze des Gehäuses, im selben Maßstab:

- **Cabinet unten:** der Boden des Gehäuses von oben, in seinen Wänden, hinten oben und die
  Münztür unten.
- **Backbox:** ihre Rückwand von vorn.
- **Die Seitenansicht** unter der Backbox zeigt, wo beide in der Maschine liegen.

- **Kein Artwork von unten:** das Holz mit seinen Löchern und Inserts, so wie es unter dem
  Spielfeld aussieht. `Aus VPX-Tisch` übernimmt es mit dem Bild. `Unterseite zeichnen` nimmt es
  ohne Nachfrage aus dem Tisch des Projekts ([Maschine](04-machine.md), Dateien); sein Menü,
  oder `Unterseite aus VPX-Tisch …`, wenn das Projekt keinen hat, aus einem anderen Tisch. Keiner von beiden übernimmt
  sonst etwas aus dem Tisch, schon gar nicht die Positionen. Ohne Tisch: schlichtes Holz.
- **Was der Tisch sagt:** Die Inserts sind seine Insert-Lichter (ihr Bild ist das des Spielfelds,
  oder sie liegen auf einer Ebene namens Inserts), die Löcher die durchsichtigen Stellen seines
  Bilds und seine Kicker (Saucers, Scoops, Popper hinter Wänden, das Outhole und der Trog; kein
  Autoplunger). Was ein Tisch nur als 3D-Modell hat, ein in ein Primitive geschnittenes Loch,
  die Öffnung einer Rampe, wird nicht gezeichnet.
- **Welche Boards:** alle echten Boards, jedes in dem Bereich, den sein Formular nennt
  (`Eingebaut`). Eines, das noch nicht platziert ist, steht grau in der Liste. Ein Board ohne
  Einbauort zeigt, wo sein Name es vermuten lässt (`Playfield 2`: vermutlich unter dem
  Spielfeld); `Vorgeschlagene Einbauorte übernehmen` setzt das für alle in einem Schritt.
- **Platzieren:** ein Board in der Liste wählen und dorthin klicken, wo es sitzt: unter dem
  Spielfeld, im Cabinet unten oder in der Backbox. Ziehen verschiebt es.
- **Der Einbauort folgt:** Ein Board, das in einen anderen Bereich gesetzt wird, ist jetzt dort
  eingebaut; sein `Eingebaut` ändert sich mit. Neben den Bereichen wird nichts platziert.
- **Der Bus-Master** steht oben in der Liste: die PPUC/CPU oder der USB-RS485-Adapter, wie
  `RS485-Bus-Master` der Maschine sagt. Er wird wie ein Board platziert und gedreht, als blauer
  Kasten; wohin er gesetzt wird, ist sein `Bus-Master eingebaut` ([Verkabelung](05-wiring.md)).
  Ein Adapter an einem PC neben der Maschine ist `Außerhalb der Maschine (an einem PC)`: Der
  Bus beginnt dann unterhalb der Vorderseite des Gehäuses.
- **Drehen:** eine Ecke des gewählten Boards greifen (die weißen Punkte; der Zeiger wird zum
  Drehpfeil) und herumziehen: in ganzen Grad, mit Shift in Schritten von 15°, der Winkel steht
  beim Drehen dabei. Oder rechtsklicken, `Links drehen (90°)`, `Rechts drehen (90°)` oder `Auf
  einen Winkel drehen …`. Die gelbe Kante ist die Oberkante des Boards, wie seine KiCad-Datei es
  zeichnet.
- **Die Größen:** auf dieser Seite.
  - `Spielfeldbreite (mm)` und `Spielfeldlänge (mm)`; nicht gesetzt, die eines WPC-Spielfelds,
    514 × 1067 mm (20,25 × 42 Zoll).
  - `Breite Cabinet unten (mm)` und `Länge Cabinet unten (mm)`; nicht gesetzt, etwa 560 × 1310 mm.
  - `Breite der Backbox (mm)` und `Höhe der Backbox (mm)`; nicht gesetzt, etwa 710 × 710 mm.
- **Die Geräte**, die auf dem Spielfeld platziert sind, erscheinen blass, um zu sehen, in wessen
  Nähe ein Board liegt.
- **Der RS485-Bus** ist vom Bus-Master durch die Boards gezogen, in der Reihenfolge ihres `Platz
  am RS485-Bus`, jedes an seinem Platz in seinem Bereich.
  - Ein Board oder Master, der noch nicht platziert ist, steht als Schild in seinem Bereich.
  - **Das Kabel legen:** die Linie ziehen, um dort eine Ecke zu machen; eine Ecke ziehen, um
    sie zu verschieben. Ein Doppelklick auf eine Ecke, oder rechtsklicken, `Ecke entfernen`,
    nimmt sie weg; `Hier gerade Linie` nimmt alle Ecken einer Verbindung weg. Ohne Ecken läuft
    das Kabel gerade von Station zu Station.
  - Die Ecken gehören zur Verbindung zwischen zwei Stationen; ändert sich die Reihenfolge am
    Bus, beginnt eine neue Verbindung gerade.
  - Das letzte Board trägt darunter den Jumper, der den Bus abschließt (`JP1`, `JP2`).
  - Unter der Liste sagt das Tool, was auf jedem Board zu setzen ist ([Verkabelung](05-wiring.md)).

Wo ein Board sitzt, sein Platz am Bus und die Größe des Spielfelds gehören nur zum Projekt: nicht
in den Spielordner.

## Dokumente

`Maschine -> Handbuch und Quellen` bewahrt das Originalhandbuch, die Regelblätter und Tipps und
die weiteren Dokumente im Projekt auf (`project/media/manuals/`) ([Maschine](04-machine.md),
Handbuch und Quellen). Wie die Bilder kommen sie nie in den Spielordner oder einen Export. Ein aus
config-tool importiertes Spiel bringt seine Handbücher mit.
