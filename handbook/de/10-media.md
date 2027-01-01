# Medien

Die Seite `Medien` einer Variante enthält die Dateien ihres Spielordners, die das Tool nicht selbst
schreibt: die Translites, die Musik, die Packs und den Rest. `Maschine -> Gemeinsame Dateien`
enthält die Dateien, die jede Variante übernimmt. Jede Änderung hier ist ein Schritt für `Bearbeiten -> Rückgängig` und kommt beim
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

## Gemeinsame und eigene Dateien

Zwei Spiele einer Maschine wollen selten dieselben Medien. Das Original-ROM zeigt das originale
Translite; ein Custom Game zeigt eigene Bilder, spielt eigene Musik oder keine.

- **Gemeinsame Dateien** gehören der Maschine, auf `Maschine -> Gemeinsame Dateien`. Jede
  Variante übernimmt sie in ihren Spielordner.
- **Eigene Dateien** gehören einer Variante, auf ihrer Seite `Medien`: ihr ROM, ihre Packs, ihr
  Backglass, das Scoreboard eines Custom Games, ihre Translites und ihre Musik. Sie kommen nur in
  den Spielordner dieser Variante und ersetzen dort eine gemeinsame Datei mit demselben Namen.
- **Eine gemeinsame Datei weglassen:** Die Seite einer Variante zeigt die gemeinsamen Dateien, die
  sie übernimmt, neben ihren eigenen, markiert mit `(gemeinsam)`. `Entfernen` auf einer gemeinsamen
  Datei lässt sie nur in dieser Variante weg; die Maschine und die anderen Varianten behalten sie.
  `Weggelassene gemeinsame Dateien` listet sie, und `Wieder übernehmen` holt eine zurück.

So reicht eine Kopie einer Datei für jedes Spiel, das sie will, und ein Spiel, das sie nicht will,
lässt sie weg, ohne eine Kopie je Spiel. Dokumente stehen unter `Handbuch und Quellen`
([Maschine](04-machine.md)).

Ein Import legt die eigenen Dateien des Spiels (alles unter `pinmame/`, `pup/` und `scoreboard/`
und eine `.directb2s`) auf seine Variante, den Rest als gemeinsame Dateien auf die Maschine.
Ältere Projekte behalten ihre Dateien bei der Maschine, wo jede Variante sie übernimmt, bis sie
eine weglässt.

## Translite

Zwei Bilder nebeneinander, mit Vorschau:

- **Im Spiel** ist `translite-on.<ext>`, angezeigt, während ein Spiel läuft.
- **Attract-Modus** ist `translite-off.<ext>`, angezeigt zwischen den Spielen.

`Auswählen...` (oder `Ersetzen...`) nimmt ein Bild (PNG, JPEG, BMP, WebP). Das Tool benennt es
so, wie ppuc danach sucht; ein Translite unter einem anderen Namen, den ppuc stattdessen nehmen
würde (`translite.png`, `translite-attract.png`), wird ersetzt. `Entfernen` nimmt es aus dem
Spiel; ein gemeinsames Translite wird nur in dieser Variante weggelassen.

## Musik

Die Musik des Spiels, abgespielt von ppucs Musik-Player, und der **Titel** und der **Credit**,
die seine Song-Auswahl anzeigt. Sie werden als `music/tracks.yaml` geschrieben. Die Liste gehört
der Variante: Jedes Spiel hat seine eigene und spielt jede Datei seines Ordners `music/`; einen
gemeinsamen Titel, den ein Spiel nicht spielen soll, lässt `Entfernen` darin weg.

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

## PUP- und AltSound-Packs bearbeiten

Ein PPUC-Spiel ohne ROM bringt eigene Videos und Sounds mit: Die Regeln lösen einen PUP-Trigger
mit `ppuc.pupTrigger("D", n, 1)` aus und senden einen Sound-Befehl mit `ppuc.soundCommand(id)`.
Die beiden Editoren decken ab, was ein solches Spiel von seinen Packs braucht, und nicht mehr.

- **Öffnen:** Wähle unter `Sound-, Video- und Farb-Packs` ein PUP- oder AltSound-Pack und klicke
  `Bearbeiten...`, oder doppelklicke es.
- **Neu anlegen:** `Leeres Pack...` im Menü von `PUP-Pack hinzufügen...` oder `AltSound-Pack
  hinzufügen...`. Ein PUP-Pack fragt nach seinem Ordnernamen, vorgegeben der des ROMs, denn PUP
  sucht das Pack darüber; ein AltSound-Pack kommt unter das ROM.
- **Übernehmen:** `OK` übernimmt alle Änderungen des Editors als einen Schritt ins Projekt, den
  `Bearbeiten -> Rückgängig` zurücknimmt. `Abbrechen` ändert nichts.
- **Was bleibt:** Eine Zeile, die du nicht änderst, wird geschrieben, wie sie war, mit ihren
  Anführungszeichen, Zeilenenden und ihrer Kodierung. Spalten, die der Editor nicht zeigt,
  bleiben erhalten, ebenso alle anderen Dateien des Packs (Videos, Samples, `altsound.ini`,
  `loops.json`).
- **Probleme:** Unter der Tabelle listet der Editor, was VPX auslassen würde: eine Playlist ohne
  ihren Ordner, eine Datei, die einer Playlist fehlt, ein Sample, das dem Pack fehlt. Ihre Zeilen
  sind markiert. Ein Doppelklick auf ein Problem zeigt seine Zeile.

Ein Feld kann kein `"` enthalten: Weder PUP noch AltSound können eines lesen. AltSound teilt eine
Zeile außerdem an jedem Komma, deshalb wird ein Komma in einem AltSound-Feld zu einem Leerzeichen.

### PUP-Pack

Drei Reiter, einer je Datei des Packs:

- **Trigger** (`triggers.pup`): was wann spielt.
  - `Trigger`: `D<n>` für `ppuc.pupTrigger("D", n, 1)` der Regeln; `D0` spielt, wenn das Pack
    startet.
  - `Screen`, `Playlist` und `Datei`: wo er spielt und was. Ohne Datei spielt die nächste der
    Playlist.
  - `Aktion`: wie er spielt. `Loop` wiederholt ihn, bis ein anderer Trigger spielt; `Normal`
    spielt ihn einmal.
  - `Priorität`: Ein Trigger spielt über einem mit niedrigerer Priorität.
  - `Hinzufügen` nimmt die nächste ID und die nächste `D`-Nummer; `Duplizieren` kopiert die
    ausgewählten Trigger mit neuen Nummern. `Abspielen` öffnet die Datei des Triggers im
    Player des Systems.
- **Playlists** (`playlists.pup`): eine je Ordner des Packs. `Zufällig` spielt ihre Dateien in
  zufälliger Reihenfolge. `Videos hinzufügen...` kopiert Videos oder Bilder in den Ordner der
  ausgewählten Playlist.
- **Screens** (`screens.pup`): Screen 2 ist das Backglass-Fenster von VPX. `Position` legt einen
  Screen auf einen anderen, als `<screen>,<x>,<y>,<breite>,<höhe>` in Prozent dieses Screens;
  Trinity legt seine Szenen so in das Fenster des Scoreboards.

`Suchen` über den Triggern zeigt nur die Zeilen mit dem Text.

### Ein PUP-Pack für eine Maschine umwandeln

Ein Raspberry Pi 5 dekodiert nur HEVC-Videos in Hardware, ein Pi 3 und ein Zero 2 W nur H.264,
ein Pi 4 beides. `Werkzeuge > PUP-Pack für eine Maschine umwandeln...` wandelt jedes PUP-Pack um,
ein heruntergeladenes für eine ROM-Maschine genauso wie das eines eigenen Spiels, sodass der Pi
der Maschine jedes Video in Hardware abspielt. Dafür muss kein Projekt geöffnet sein.

- **PUP-Pack:** der Ordner des Packs, der mit `screens.pup`, oder das Zip, wie es
  heruntergeladen wurde (`Zip...`), oder der Ordner, in den es entpackt wurde.
- **Layout-Option:** für einen Download mit Optionen. Viele Packs kommen mit
  `PuP-Pack_Options/<Option>/` und einer Windows-Batchdatei je Option, die deren `.pup`-Dateien
  über die des Packs kopiert: `DMD on BG`, `Topper on BG`, `BG and Topper separate` und
  ähnliche. Der Dialog liest die Batchdateien, führt sie nie aus, und bietet die Optionen an,
  jede mit den Fenstern, die sie braucht. Was eine Batchdatei über das Kopieren aus ihrem
  Optionsordner hinaus tut, steht unter dem Pack und wird nicht gemacht.
- **Name (ROM):** der Name des umgewandelten Packs. ppuc-dmd findet ein Pack über das ROM, mit
  dem es läuft: `[Game] Rom` in `ppuc-dmd.ini` oder der Ordner der Serum-Kolorierung. Ein
  Download ist oft nach einem anderen ROM benannt (etwa `spagb_100` von Pinball Arcade für
  Ghostbusters); der Dialog schlägt den Ordnernamen des Packs ohne die Endung `b2s` vor.
- **Umgewandeltes Pack:** ein eigener Ordner, benannt wie das Pack; auf der Maschine kommt er
  nach `pupvideos/<name>`. Wählt man einen Ordner für Packs, bekommt er einen mit dem Namen.
- **Pi der Maschine:** welchen Codec die Videos bekommen.
  - `Raspberry Pi 4 oder 5 (HEVC)`: Dasselbe Pack läuft auf beiden.
  - `Raspberry Pi 3 oder Zero 2 W (H.264)`: höchstens 1920x1080. Für einen größeren Monitor
    werden die Videos kleiner codiert, in derselben Form, und der Pi vergrößert sie. Diese beiden
    Pis sind viel schwächer: Wähle wenige Fenster, und auf einem Zero 2 W lieber 1280x720 als
    1920x1080.
- **Fenster der Maschine:** welche der Fenster von PUP die Maschine zeigt, und die Größe ihres
  Monitors. `Backglass` ist Screen 2 (oder 6) von PUP, `Score-Ansicht (FullDMD)` Screen 5 (oder
  1), `Topper` Screen 0, jeweils mit allen Screens, die darin liegen.

  Bei einer Option `Topper on BG` ist der Kasten unten im Backglass der Topper (`0 Topper`).
  Eine Option `DMD on BG` lässt dort einen grauen Platz für das DMD, das ein PC auf dem
  Backglass zeigt; an einer Maschine mit echtem DMD bleibt er Hintergrund.
- **Overlay,** das letzte Feld in der Zeile eines Fensters: das Bild, das PUP über das ganze
  Fenster legt, mit Löchern, wo die Videos zu sehen sind. Packs bringen oft mehrere mit, und
  eines ist von Anfang an da.
  - `Das des Packs: ...` lässt es, wie das Pack es hat.
  - Ein anderes Bild des Packs ersetzt es, `Kein Overlay` schaltet es ab.
  - `Eigenes Bild...` nimmt ein PNG von dir mit durchsichtigen Stellen. Es wird über das Fenster
    gestreckt, also mach es in der Größe des Fensters, 1920x1080 für einen solchen Monitor. Das
    umgewandelte Pack bekommt eine Kopie; das Ausgangspack bleibt, wie es ist.

  Das Bild darunter zeigt das Overlay an seinem Platz, und der Text, wie viel es von jedem
  Screen verdeckt. Dunkle Overlays wirken auf einem Monitor hinter Glas besser als helle.
- **Hauptvideos im Vollbild, ohne den Rahmen des Packs:** Viele Packs zeichnen einen Rahmen um
  ihre Videos, mit kleinen Screens darin. Eine Backbox hat oft einen eigenen Rahmen um einen
  Monitor, der kleiner als das Backglass ist. Dann füllen die Hauptvideos (der größte Screen im
  Fenster und die an derselben Stelle) das ganze Fenster, die kleinen Screens des Rahmens werden
  abgeschaltet, und der eigene Screen des Fensters bleibt dahinter. Auch das Overlay des Packs
  fällt weg, außer du wählst eines. `Füllen, an den Rändern
  beschnitten` füllt das Fenster und schneidet ab, was übersteht; `Einpassen, schwarze Ränder`
  zeigt das ganze Video. Ein Topper, den eine Option ins Backglass legt, gehört zum Rahmen und
  fällt ebenfalls weg: Wähle dann eine Option ohne ihn.
- **DMD-Trigger:** wer an einer PPUC/DMD-Maschine die `D`-Trigger des Packs auslöst (`[PUP]
  Triggers` in `ppuc-dmd.ini`). `Automatisch` nimmt die PUP-Trigger der Serum-Kolorierung, wenn
  sie welche hat, sonst die eigenen DMD-Bilder des Packs (`PuPCapture`). Eine Kolorierung mit
  PUP-Triggern wurde für ein bestimmtes Pack gemacht: Für ein anderes Pack wähle `Die DMD-Bilder
  des Packs`, und Serum koloriert nur.
- **Ton:** Ist `Ton des Packs abspielen` aus, laufen die Videos stumm (`Sound = 0` unter
  `[PUP]` in `ppuc-dmd.ini`), für Packs, deren Ton die Maschine nicht braucht. Die Maschine
  dekodiert den Ton dann gar nicht erst; ein AltSound-Pack bleibt zu hören. Das umgewandelte Pack behält ihn, ändern muss man nur die Zeile.

Unter den Fenstern zeigt der Dialog, was das für das Pack bedeutet, bevor etwas passiert: ein
Bild der Fenster mit jedem Screen darin, mit Nummer und Namen aus `screens.pup` (grau der eigene
Screen des Fensters, Hintergrund oder Rahmen; orange die Screens darin; blau die Hauptvideos im
Vollbild), jeden gezeigten Screen mit seiner Größe in Pixeln, die abgeschalteten Screens und wie viele Videos umgewandelt
werden.

Was der Download außerdem braucht, geschieht nebenbei:

- **Das Pack mit den Medien** wird genommen, wenn der Download mehrere Pack-Ordner hat (ein
  PinUP-Pack hat oft einen nur mit den `.pup`-Dateien und `PuPCapture` und einen mit allem, auf
  `b2s` endend).
- **`PuPCapture`,** die DMD-Bilder, mit denen die Trigger verglichen werden, kommt aus dem
  Nachbarordner, wenn das Pack mit den Medien es nicht hat, und bleibt immer erhalten, unter
  welchem Screen das Pack es auch führt.
- **Batchdateien, die Optionsordner und das Readme** bleiben aus dem umgewandelten Pack.
  `Readme...` zeigt das Readme; seine Windows-Schritte sind nicht nötig.

Der Reiter `Videos` führt die Videos einzeln auf:

- **Vor dem Umwandeln:** Codec und Größe, die jedes Video bekommt, und die PUP-Screens, die es
  abspielen.
- **Beim Umwandeln:** Der Dialog wechselt auf diesen Reiter und hakt jedes fertige Video ab, mit
  Codec, Bildgröße und Dateigröße des Originals und des umgewandelten Videos.
- **`Status`** sagt, was geschah: `umgewandelt`, `kopiert` (es passte schon oder hat
  Transparenz), `unverändert` seit dem letzten Lauf oder `fehlgeschlagen` mit dem Grund von
  ffmpeg.

Nach dem Umwandeln steht im Fortschrittsbalken `Fertig`, `Schließen` ist der Knopf, den die
Eingabetaste drückt, und `Erneut umwandeln` wandelt noch einmal in denselben Ordner um (nur, was
sich geändert hat). Der Dialog sagt, wohin der Ordner an einer PPUC/DMD-Maschine kommt
(`pup/pupvideos/<name>` auf der Boot-Partition der SD-Karte), und welche Zeilen `ppuc-dmd.ini`
braucht.

- **Jedes Video** wird in genau der Größe umgewandelt, in der es zu sehen ist; ein
  Video, das die halbe Backglass füllt, bekommt die Hälfte ihrer Pixel.
  Läuft es auf mehreren Screens, bekommt es die Größe des größten.
- **Was die Maschine nicht zeigt,** bleibt weg und wird nicht umgewandelt: die Videos eines
  Toppers, wenn es keinen gibt. Seine Screens stehen im umgewandelten `screens.pup` auf `Off`.
- **Videos mit Transparenz** werden unverändert kopiert und aufgelistet: Beide Codecs haben hier
  keine, also dekodiert der Pi sie in Software.
- **Erneut in denselben Ordner** wandelt nur um, was sich geändert hat, und entfernt, was ein
  abgeschaltetes Fenster nicht mehr braucht. Der Ordner merkt sich seine Fenster,
  Overlays und seinen Pi (`ppuc-screens.ini`): Wählt man ihn wieder, kommen sie zurück. Für einen anderen
  Pi wird jedes Video neu umgewandelt.

Ein Projekt macht das von selbst: Wenn die Monitore der Maschine sagen, welches PUP-Fenster jeder
zeigt (`Monitore` unter `Anzeigen`, Spalte `PUP-Fenster`), wandelt `Auf USB-Stick exportieren...`
die PUP-Packs des Spiels dafür um, mit einem Fortschrittsfenster und `Abbrechen`; ein erneuter
Export auf denselben Stick wandelt nur um, was sich geändert hat. `PUP-Videos für` unter den
Monitoren sagt, welchen Pi die Maschine hat. Ohne PUP-Fenster auf den Monitoren werden die Packs
unverändert kopiert.

Die Umwandlung braucht `ffmpeg` mit libx265 für HEVC und libx264 für H.264 (das von Homebrew hat
beide): `Einstellungen > Ausführen > ffmpeg`, sonst das im PATH. Das Umwandeln dauert eine Weile;
`Abbrechen` hält nach dem laufenden Video an, und erneutes Umwandeln macht dort weiter. Auf der
Kommandozeile: `ppuc-config pup-convert <Pack> <Zielordner> --backglass 1920x1080 --topper off`,
mit `--codec h264` für einen Pi 3 oder Zero 2 W; ein heruntergeladenes Zip nimmt `--option N` (ein
Lauf ohne listet die Optionen auf), und `--fullscreen fill` oder `--fullscreen fit` zeigt die
Hauptvideos im Vollbild. `--overlay` nimmt eines der Overlays des Packs (ein Lauf mit `--dry-run`
listet sie auf), ein eigenes PNG oder `none`.

### AltSound-Pack

Eine Tabelle, `altsound.csv`: eine Zeile je Sound-Befehl (`ID`, hexadezimal) mit dem Sample, das
er spielt. Mehrere Zeilen mit derselben ID sind ein Sound, und AltSound spielt zufällig eines
ihrer Samples.

- `Kanal`: Musik (0) spielt jeweils eine; ein Jingle (1) pausiert die Musik oder macht sie
  leiser; ein Soundeffekt (-1) spielt über allem.
- `Lautstärke` ist die des Samples, `Ducking` die der Musik, während es spielt (unter 0: Die
  Musik pausiert). `Schleife` und `Stopp` sind Kästchen.
- `PPUC-Spalten` zeigt die Spalten, die PPUCs libaltsound nach den klassischen liest: Gruppen,
  Stopps, Schleifenpunkte und Ducking-Rampen. Andere AltSound-Player lassen sie aus. Ein Wert in
  einer Spalte, die die Datei noch nicht hat, fügt diese Spalte hinzu.
- `Samples hinzufügen...` kopiert Sound-Dateien nach `samples/`, mit je einer Zeile. Sie nehmen
  die IDs ab 0x1000, die das Pack noch nicht verwendet: die eigenen Sounds eines Spiels, die kein
  ROM sendet.
- `Abspielen` öffnet das Sample der Zeile im Player des Systems.

Der Editor öffnet AltSound-Packs mit einer `altsound.csv`. G-Sound-Packs (`g-sound.csv`) und
Legacy-Packs werden angezeigt, aber nicht bearbeitet.

## Weitere Dateien

Alles Weitere im Spielordner: das ROM (`pinmame/roms/`), Kolorierungen
(`pinmame/altcolor/<rom>/`). Auf `Maschine -> Gemeinsame Dateien` zeigt die Liste jede gemeinsame
Datei, die Translites und die Musik eingeschlossen. `Hinzufügen...` fragt nach der Datei, dann nach dem
Ordner, in den sie kommt. `Entfernen` nimmt die ausgewählten Dateien heraus, `Speichern unter...`
speichert eine dort, wo du willst. Folienbilder werden bei ihren Folien gewählt (siehe
[Folien](11-slides.md)). Die erzeugten Dateien (`io-boards.yaml`, `game.yaml`, `ppuc.ini`,
`rules/`, `music/tracks.yaml`, `slides/slides.yaml`) sind hier keine Dateien: Sie werden aus dem
Projekt geschrieben.
