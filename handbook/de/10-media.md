# Medien

`Maschine -> Medien` enthält die Dateien des Spielordners, die das Tool nicht selbst
schreibt. Jede Änderung hier ist ein Schritt für `Bearbeiten -> Rückgängig` und kommt beim
Speichern in die Projektdatei.

## Die Bibliothek

`Bibliothek`, ganz unten im Baum, zeigt jede Datei des Projekts einmal: ROMs, AltSound- und
PUP-Packs, Einfärbungen, Scoreboards, Backglasses, Tische, Bilder, Videos, Sounds, Musik und
Dokumente. Ein Pack oder ein Scoreboard ist ein Eintrag für seinen Ordner. Wähle einen Typ oder
suche nach dem Namen; das Raster zeigt Bilder als Vorschaubilder. Daneben steht der gewählte
Eintrag: ein Bild groß, ein PDF (ein gescanntes Handbuch) Seite für Seite, ein Video oder ein Sound zum Abspielen an Ort und Stelle (`Abspielen`,
`Stopp`), die Dateien eines Packs, jede davon mit Vorschau, und wer ihn nutzt („Translite von
Trinity“, „Bild der Folien So wird gespielt“). `Dorthin gehen` oder ein Doppelklick öffnet die
Seite, auf der er genutzt wird.

Ein Bild oder ein PDF lässt sich vergrößern, um eine gescannte Seite zu lesen: Cmd/Strg mit dem
Mausrad oder zwei Finger auf dem Trackpad, und `+`, `−` und `Einpassen` unter der Vorschau. Ein
vergrößertes Bild verschiebt sich mit dem Mausrad oder durch Ziehen; ein PDF scrollt. Ein Build
ohne Qt PDF öffnet ein PDF stattdessen im Viewer des Systems.

Die Formulare wählen aus der Bibliothek: `Auswählen...` beim Translite, `Bild hinzufügen...` bei einer
Folie und beim Spielfeld, `Auswählen...` neben `Image` und `SelectedImage` der Startmenü-Karte, `Aus
der Bibliothek...` bei der Musik und im Menü jedes Packs. Ist ein Bild der Karte eine Datei aus dem
Spielordner, wird es so benannt, wie es ist; jedes andere kommt in das `menu/` der Variante. Die Auswahl zeigt nur, was das
Formular nimmt, mit derselben Vorschau; `Aus einer Datei...` nimmt stattdessen eine Datei von der
Festplatte. Eine Datei aus der Bibliothek für ein anderes Spiel oder einen anderen Ort ist dann
auch die dieses Spiels: dieselbe Datei, dort abgelegt, wo dieses Spiel sie sucht.

## Eigene Dateien einer Variante

Jede Variante hat ebenfalls eine Seite `Medien`, für ihre eigenen Dateien: ihr ROM, ihre AltSound-
und PUP-Packs, ihre Einfärbung, ihr Backglass, das Scoreboard eines Custom Games oder ein eigenes
Translite. Sie kommen nur in den Spielordner dieser Variante und ersetzen dort die gleichnamige
Datei der Maschine; die Dateien der Maschine sind in jedem Spielordner. Musik gehört der Maschine;
Dokumente stehen unter `Handbuch und Quellen` ([Maschine](04-machine.md)).

Ein Import legt die eigenen Dateien des Spiels (alles unter `pinmame/`, `pup/` und `scoreboard/`
und eine `.directb2s`) auf seine Variante, den Rest auf die Maschine. Ältere Projekte behalten
ihre Dateien bei der Maschine, wo jede Variante sie hat.

## Translite

Zwei Bilder nebeneinander, mit Vorschau:

- **Im Spiel** ist `translite-on.<ext>`, angezeigt, während ein Spiel läuft.
- **Attract-Modus** ist `translite-off.<ext>`, angezeigt zwischen den Spielen.

`Auswählen...` (oder `Ersetzen...`) nimmt ein Bild (PNG, JPEG, BMP, WebP). Das Tool benennt es
so, wie ppuc danach sucht; ein Translite unter einem anderen Namen, den ppuc stattdessen nehmen
würde (`translite.png`, `translite-attract.png`), wird ersetzt. `Entfernen` nimmt es aus dem
Spiel.

## Musik

Die Musik des Spiels, abgespielt von ppucs Musik-Player, und der **Titel** und der **Credit**,
die seine Song-Auswahl anzeigt. Sie werden als `music/tracks.yaml` geschrieben.

- `Hinzufügen...` fügt Audiodateien zu `music/` hinzu, betitelt nach ihren Dateinamen.
- Bearbeite einen Titel in seiner Zelle. Doppelklicke einen Credit, um ihn zu bearbeiten: Er
  darf über mehrere Zeilen gehen, wenn die Lizenz eines Tracks das verlangt ("Music track: ...
  by ...", "Source: ...").
- `Entfernen` nimmt die ausgewählten Tracks heraus, mit ihren Titeln.
- `Anhören` (oder ein Doppelklick auf die Datei) öffnet den Track im Player des Systems.

Ein Titel, dessen Datei fehlt, wird rot angezeigt: Entferne ihn oder füge die Datei erneut
hinzu. Ein aus config-tool importiertes Spiel behält die Titel und Credits, die config-tool
hatte.

## Sound-, Video- und Farb-Packs

Ein **AltSound**-Pack (die Sounds des ROMs ersetzt), eine **Einfärbung** (Serums `.cRZ` oder
VNI/PAL: das DMD des ROMs in Farbe) und ein **PUP**-Pack (Videos für PinUP Player) kommen als
Zip-Archive oder als Ordner, wie Visual Pinball X sie hält. `AltSound-Pack hinzufügen...`,
`Einfärbung hinzufügen...` und `PUP-Pack hinzufügen...` nehmen das Zip (`Aus einem Zip...`) oder den Ordner
des Packs (`Aus einem Ordner...`) und legen seine Dateien dort ab, wo config-tool sie abgelegt hat:

- ein AltSound-Pack nach `pinmame/altsound/<rom>/` (das ROM ist `[Game] Rom` aus `ppuc.ini`);
  ein Pack, das alles in einen Ordner verpackt, wird ausgepackt;
- eine Einfärbung nach `pinmame/altcolor/<rom>/`, genauso ausgepackt; sie schaltet `AltColor`
  ein ([Spiele](07-games.md), Pakete und Regeln);
- ein PUP-Pack nach `pup/pupvideos/<sein Ordner>/`, dem Ordnernamen, den das Pack mitbringt (PUP
  sucht das Pack darüber), oder nach `pup/pupvideos/<rom>/`, wenn es keinen mitbringt.

Ein Pack ersetzt das in seinem Ordner. `__MACOSX` und `.DS_Store` von macOS werden ausgelassen,
und ein Zip mit einem Eintrag, der aus seinem Ordner herauszeigt, wird ganz abgelehnt. Die
Dateien werden erst beim Speichern des Projekts aus dem Zip oder dem Ordner gelesen, nicht vorher:
Packs werden gigabytegroß. Behalte sie, bis du gespeichert hast. `Entfernen` nimmt das ausgewählte
Pack heraus.

Ein Projektordner hält die Packs, die Musik und den Tisch aus seinen eigenen Dateien heraus, in
seinen Tischordnern (siehe [Projektdateien](02-project-files.md)), damit ein Repository sie nicht
enthält. Ein Pack-Ordner kann auch von Hand in den Tischordner der Variante kopiert werden; das
nächste Öffnen findet ihn.

Ein aus config-tool importiertes Spiel bringt seine Packs mit, auf dieselbe Weise ausgepackt.

## Weitere Dateien

Alles Weitere im Spielordner: das ROM (`pinmame/roms/`), Kolorierungen
(`pinmame/altcolor/<rom>/`). `Hinzufügen...` fragt nach der Datei, dann nach dem
Ordner, in den sie kommt. `Entfernen` nimmt die ausgewählten Dateien heraus, `Speichern unter...`
speichert eine dort, wo du willst. Folienbilder werden bei ihren Folien gewählt (siehe
[Folien](11-slides.md)). Die erzeugten Dateien (`io-boards.yaml`, `game.yaml`, `ppuc.ini`,
`rules/`, `music/tracks.yaml`, `slides/slides.yaml`) sind hier keine Dateien: Sie werden aus dem
Projekt geschrieben.
