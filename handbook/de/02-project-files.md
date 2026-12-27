# Projektdateien

Ein Spiel ist eine Datei, seine Projektdatei: `<game>.ppuc`. Jedes Speichern schreibt sie.

Innen ist sie ein Zip-Archiv mit zwei Teilen:

- **Der Spielordner**: `io-boards.yaml`, `game.yaml`, `ppuc.ini`, `rules/` sowie ROM,
  Translites, Musik und Packs. Entpackt ist das ein Ordner, den `ppuc-pinmame --game` startet. Das
  Tool schreibt diese Dateien bei jedem Speichern neu aus dem Projekt, also bearbeite das Projekt,
  nicht sie. Wurde eine davon außerhalb des Tools geändert, sagt das Öffnen des Projekts es dir.
- **Das Projekt**, in `project/`: jedes Board, jeder Schalter, Ausgang, LED-String und jede Regel
  als eigener Eintrag, mit einer ID, die er sein ganzes Leben behält, und damit, wer ihn zuletzt
  geändert hat und wann. Gemeinsames Arbeiten an einem Spiel wird darauf aufbauen.

### Speichern und Exportieren im Überblick

Speichern schreibt das Projekt, an dem du weiterarbeitest. Exportieren schreibt Spielordner zum
Spielen, ohne das Projekt.

| Menü | Schreibt | Wofür |
|---|---|---|
| `Datei -> Speichern unter...` | eine Projektdatei `<game>.ppuc`, die Medien darin | eine Datei zum Aufheben oder Kopieren; eine Maschine spielt sie, wie sie ist (Ausführen) |
| `Datei -> Als Projektordner speichern...` | einen Projektordner und seine Tischordner in `tables/` | ein git-Repository (Projektordner, Tischordner) |
| `Datei -> Speichern` | die geöffnete Projektdatei oder den Projektordner | |
| `Datei -> Exportieren...`, Eine Variante für die Maschine | den Spielordner einer Variante, oder ein Zip davon | eine Maschine mit älterem ppuc, das Spiel allein (Ein Spiel exportieren) |
| `Datei -> Exportieren...`, Alle Varianten mit Startmenü | einen Games-Ordner für `ppuc-menu`, einen Ordner je Variante | das Startmenü |
| `Datei -> Exportieren...`, Ein Custom Game für Visual Pinball X | das Spiel in `ppuc/` neben einem Tisch deiner Wahl | einen VPX-Tisch außerhalb der Tischordner |
| `Datei -> Exportieren...`, Ein Tischpaket | den Tischordner einer Variante als Zip | ein Spiel weitergeben, für VPX und für eine Maschine |
| `Datei -> Auf USB-Stick exportieren...` | jede Variante mit Startmenü in den Games-Ordner des Sticks | die Maschine (Auf dem USB-Stick der Maschine) |
| `Ausführen -> Mit ppuc-pinmame spielen...` | die Variante in einen eigenen Ordner, dann startet es sie | auf diesem Computer spielen (Aus dem Tool spielen) |
| `Ausführen -> In Visual Pinball X spielen...` | den Tischordner der Variante, dann startet es VPX darauf | in VPX spielen |

Ein Export in einen Ordner, der das Spiel schon enthält, behält, was die Maschine dort geschrieben
hat (`state/`). Die Kommandozeile (`ppuc-config`) kann jedes davon; siehe das Ende von Tischordner.

Die eigenen Dateien des Autors bleiben im Projekt und aus jedem Export, Spielordner und
Tischordner heraus. Das sind:
- Skripte: `.py`, `.sh`, `.bat`, `.ps1` und ähnliche, etwa ein Skript, das die Bilder des
  Scoreboards gemalt hat (ppuc spielt nur Lua);
- Tabellen und Dokumente: `.xlsx`, `.ods`, `.docx`;
- Quelldateien von Bildern, Klängen und Videos: `.psd`, `.xcf`, `.kra`, `.blend`.

Eine Kopie, die ein älterer Export im Spielordner eines Tischordners gelassen hat, verschwindet
beim nächsten Speichern.

Ein Speichern, das länger dauert (Medien zu kopieren, Tischordner zu schreiben), zeigt einen
Fortschrittsbalken: Er nennt, was gerade geschrieben wird, eine Datei oder einen Tischordner,
und rückt für jedes einen Schritt vor. Das Fenster wartet, bis das Speichern fertig ist.

### Projektordner

Ein Projekt kann auch ein Ordner sein: die entpackte Projektdatei, dieselben Einträge als Dateien.
Er ist dafür gedacht, ein Spiel in einem Git-Repository zu führen, in dem jede Änderung als
lesbarer Diff erscheint und eine Regel eine eigene `.lua`-Datei in `project/rules/` ist.

- `Datei -> Als Projektordner speichern...` speichert in einen leeren Ordner oder erneut in einen
  Projektordner. `Speichern` schreibt danach in den Ordner.
- `Datei -> Projektordner öffnen...` öffnet ihn (den Ordner mit `project/manifest.json`), oder
  den einen Projektordner direkt im gewählten Ordner: Ein Spiel-Repository mit seinem Projekt in
  einem Unterordner (`PPUC_Game_Congo/Congo`) öffnet sich mit der Wahl des Repositorys.
- Das Tool erkennt seine eigenen Dateien an der Liste in `project/manifest.json` und nimmt alles in
  `project/media/` ebenfalls als Teil des Projekts (ein Handbuch oder eine Datei einer Variante, von
  Hand oder per Skript dort abgelegt). Alles andere im Ordner bleibt unberührt: README und Werkzeuge eines Repositorys, `.git`, versteckte Dateien. Was
  das Projekt nicht mehr hat (eine entfernte Regel, eine Datei), löscht das nächste Speichern. Eine
  Datei mit unverändertem Inhalt wird nicht neu geschrieben.
- Eine im Ordner bearbeitete Lua-Datei einer Regel, im Editor oder per Skript, liest das nächste
  Öffnen. Die erzeugten Dateien (`io-boards.yaml`, `rules/`, ...) werden wie bei der Projektdatei
  aus dem Projekt neu geschrieben.
- Ändert ein anderes Programm den Projektordner (oder die Projektdatei), während er hier offen ist
  – Claude Code, `git pull`, `ppuc-config add-rule`, ein Editor –, merkt das Tool es: wenn das
  Fenster nach vorn kommt, und solange es vorn ist, wenn sich der Ordner ändert. Es fragt:
  `Neu laden` übernimmt die Änderungen (und verwirft die hier nicht gespeicherten), `Diese Fassung
  behalten` arbeitet mit der des Fensters weiter. `Speichern` schreibt nie ungefragt über eine
  solche Änderung: `Darüber speichern`, `Neu laden` oder `Abbrechen`.
- `ppuc-config import <Projektdatei> <Ordner>` macht aus einer Projektdatei einen Projektordner,
  `ppuc-config import <Ordner> <Datei>.ppuc` umgekehrt.

### Tischordner

Die großen Dateien, mit denen ein Spiel spielt, liegen nicht zwischen den Dateien eines
Projektordners, damit ein Repository das Spiel enthält und nicht Gigabytes an Medien: der Tisch
von Visual Pinball X (`.vpx`) und sein Backglass (`.directb2s`), das ROM, die PUP- und
AltSound-Packs und die Musik. Ein Projektordner hält sie in `tables/` neben `project/`, einen *Tischordner* je
Variante, so angelegt, wie Visual Pinball X einen Tisch mit allem hält, womit er spielt:

```
tables/dirty-harry-trinity/
  ppuc_trinity.vpx                   der Tisch
  ppuc_trinity.ppuc.yaml             spielt das Custom Game statt des ROMs des Tisches
  ppuc/trinity/                      der Spielordner der Variante: ppuc.ini, rules/, music/, ...
  pinmame/altsound/ppuc_trinity/     das AltSound-Pack (pinmame/roms/ bei einer ROM-Variante)
  pupvideos/ppuc_trinity/            das PUP-Pack
```

- Jedes Speichern schreibt den Tischordner jeder Variante: den Spielordner nach `ppuc/<Name>/`,
  benannt nur nach der Variante (der Tischordner trägt den Namen der Maschine), das ROM und die Packs dorthin, wo die Plugins PinMAME, AltSound und PUP von VPX sie suchen. Ein
  Tischordner ist spielbereit: Öffne seinen Tisch in Visual Pinball X oder starte ihn mit
  ppuc-pinmame.
- Die eigenen Medien der Maschine (Musik für jede Variante) liegen in `tables/shared/`, und der
  Tischordner jeder Variante bekommt eine Kopie.
- Die Einstellungen von Visual Pinball X für den Tisch, `<Tisch>.ini` neben der `.vpx` (VPX legt
  sie über seine eigenen Einstellungen, etwa die Fenstergrößen des Tisches), sind keine lokale
  Datei. Füge sie auf der Seite `Medien` der Variante als `ppuc_trinity.ini` hinzu: Das Projekt
  behält sie (in git), und jedes Speichern schreibt sie neben den Tisch.
- Ein eigenes Spiel mit Scoreboard bekommt `Priority.PPUC_Scoreboard = 100` in `[Backglass]` und
  `[ScoreView]` dieser Datei, geschrieben bei jedem Speichern, mit oder ohne eine eigene. Das
  Scoreboard von PPUC zeichnet die B2S und die Szenen von PUP selbst, also muss es vor deren
  Renderern kommen; viele Kabinette stellen den von PUP über alle anderen. Eine Priorität, die
  deine Datei setzt, bleibt.
- `tables/` ignoriert sich selbst für git (mit einem eigenen `.gitignore`). Dateien werden dorthin
  kopiert, und erneut nur, wenn sie sich geändert haben.
- Eine Datei, die du von Hand in einen Tischordner legst (ein Video nach `pupvideos/<rom>/`, einen
  Tisch), gehört beim nächsten Öffnen zum Projekt, wie eine auf der Seite `Medien` hinzugefügte.
  Was das Projekt nicht mehr hat, wird beim nächsten Speichern entfernt; was VPX oder eine
  Maschine beim Spielen schreibt (`cache/`, NVRAM, `state/`), bleibt.
- Ein Tischordner ist nach dem Titel der Maschine, dem der Variante und ihrem ROM benannt. Ändert
  sich einer davon, benennt das nächste Speichern den Tischordner und seinen Spielordner um, mit
  allem darin: dem Tisch, dem ROM, den Packs, dem NVRAM. Ein in `project/game.json` geänderter
  Titel vor `ppuc-config save` ebenso.
- Eine Projektdatei (`.ppuc`) hält ihre Medien wie bisher in sich; ihre Tischordner, geschrieben,
  wenn sie in VPX spielt oder als Tischpaket exportiert wird, liegen in `<Name> tables/` daneben.

Auf der Kommandozeile schreibt `ppuc-config export <Projekt> <Ordner> --variant <Titel>` den
Spielordner einer Variante, `ppuc-config stick <Projekt> <Spieleordner>` das, was `Auf USB-Stick
exportieren` schreibt, `ppuc-config vpx <Projekt> <Tisch.vpx> --variant <Titel>` ein Custom
Game neben einen Tisch von Visual Pinball X, und `ppuc-config table <Projekt> [<Paket.zip>]
--variant <Titel>` den Tischordner einer Variante, oder mit einem `.zip` ihr Tischpaket
(`--without-packs` für das kleine).
`ppuc-config save <Projekt>` öffnet und speichert eine Projektdatei oder einen Projektordner wie
`Datei -> Speichern`, damit von Hand in einen Tischordner gelegte Dateien zum Projekt gehören;
`ppuc-config add-variant <Projekt> <Spiel> [--title <Titel>]` fügt ein weiteres Spiel der
Maschine als Variante hinzu, wie `Datei -> Variante hinzufügen aus...`. `ppuc-config new-variant
<Projekt> --title <Titel> [--rom <Name>]` fügt ein Spiel ohne ROM auf dem Kit hinzu, mit
eingeschaltetem Spielablauf (`--rom`: der ROM-Name, nach dem ein VPX-Tisch fragt), und
`ppuc-config add-rule <Projekt> --title <Titel> [--variant <Titel>] [--role game|effect]
[--weight <n>]` eine Lua-Regel; der Befehl nennt die Datei, in die ihr Lua kommt.
`ppuc-config addon <Projekt> [<Ordner oder Zip des Add-ons>] [--variant <Titel>] [--kit <ppucs
lua/kit>]` listet die Kit-Add-ons des Projekts, oder fügt eines hinzu oder aktualisiert es und
lässt es mit `--variant` diese Variante nutzen (`--remove <Name>` nimmt eines heraus). Ein
Bestandteil, den ein Befehl ändert, bekommt als Autor `--author <Name>`, ohne die Option den
Anmeldenamen.

### Mit Claude Code

An einem Projektordner in einem git-Repository kann Claude Code oder ein anderer Coding-Agent
arbeiten. Zwei Arten von Dateien sagen dem Agenten, wie das Projekt funktioniert. Sie kommen in
das Repository: den Ordner mit `.git` über dem Projektordner, sonst den Projektordner selbst.

- **`AGENTS.md`:** die Arbeitsregeln des Projekts und wie seine Teile zusammenhängen. Das
  Projekt ist die Wahrheit, neue Teile gehen über `ppuc-config`, Quellen werden mit ihrem Kürzel
  zitiert, die beiden Handbücher werden mit den Regeln gepflegt. Dazu Maschine und Varianten,
  VPX-Tische und Backglasses, die Boards und ihre Verkabelung und das GI. Sie verlinkt die
  Kapitel dieses Handbuchs, statt sie zu wiederholen.
- **Drei Skills** unter `.claude/skills/`, die Schritte, mit denen PPUC-Spiele entstehen:
  - `reverse-engineer-rom`: von einem ROM und seinem Handbuch zu einer Maschine und einem
    Lua-Spiel im Projekt, mit wpc-re;
  - `fill-gaps-from-sources`: was die Regelblätter und Tipps unter `Handbuch und Quellen`
    beschreiben, das Lua-Spiel aber noch nicht tut;
  - `add-mode`: ein neuer Mode nach den Wünschen des Autors, zuerst im Spielerhandbuch, dann
    die Lua-Regel, ein Test und `ppuc-config check`.

**Wann das Tool sie schreibt:**

- **Ein neues Projekt:** wenn es zum ersten Mal als Projektordner gespeichert wird.
- **Beim Öffnen eines Projektordners**, dessen Repository keine `AGENTS.md` hat: Das Tool bietet
  an, sie zu schreiben, einmal. Bei Nein fragt es für dieses Repository nicht wieder.
- **`Datei -> Agent-Dateien schreiben (AGENTS.md, Skills)...`:** schreibt die Skills neu, so wie
  das Tool sie jetzt hat. Eine vorhandene `AGENTS.md` bleibt.
- **Die Kommandozeile tut dasselbe:** `ppuc-config agents <Projektordner> [<Repository>]`, mit
  `--update` die Skills neu.

Die `AGENTS.md` gehört dir, sobald sie geschrieben ist: Ändere sie, wie das Projekt es braucht.
Das Tool überschreibt sie nie. Die Skills gehören dem Tool.

## Ausführen

Eine Maschine führt die Projektdatei so aus, wie sie ist: Kopiere `flash.ppuc` in den Spieleordner
des Sticks (`ppuc-menu` listet sie als Spiel) oder starte `ppuc-pinmame --game flash.ppuc`. ppuc
entpackt den Spielordner daneben, in einen versteckten Ordner `.flash.ppuc.game/`, und startet
diesen; der Projektteil bleibt in der Datei. Kopierst du eine neue Version über die alte, bleibt
erhalten, was die Maschine im Betrieb geschrieben hat (Highscores, Einstellungen, PinMAMEs
Speicher): ppuc ersetzt nur, was sich im Paket geändert hat.
`Datei -> Exportieren...` gibt es für eine Maschine mit älterem ppuc, einen Spielordner ohne das
Projekt, das Startmenü mit allen Varianten und Visual Pinball X.

## Auf dem USB-Stick der Maschine

Auf einem Gehäuse mit zedmdos ist alles außer dem USB-Stick schreibgeschützt, und ppuc schreibt in
den Ordner des Spiels (sein `state/`, PinMAMEs Speicher, ein entpacktes Paket): Die Spiele gehören
auf den Stick. `Datei -> Auf USB-Stick exportieren...` fragt nach dem obersten Ordner des Sticks
und schreibt jede aktive Variante in seinen Spieleordner, je einen Ordner mit seiner
Startmenü-Karte, für `ppuc-menu`. Der Spieleordner ist `ppuc`, wenn `Einstellungen -> Ausführen`
nichts anderes sagt (zedmdos hängt den Stick als `/userdata` ein und startet
`ppuc-menu --games-dir /userdata/ppuc`). Ein erneuter Export ersetzt, was das Tool schreibt, und
behält, was die Maschine geschrieben hat.

## Aus dem Tool spielen

`Ausführen -> Mit ppuc-pinmame spielen...` (Ctrl/Cmd+R) lässt eine Variante auf diesem Computer
laufen: auf den Boards über einen USB-RS485-Adapter (wähle seinen seriellen Port, unter macOS
`/dev/cu.usbserial-...`), am Schreibtisch (keine Boards, ein Ballmodell antwortet den Spulen; für
ein Custom Game) oder ganz ohne Boards. Das Tool exportiert die Variante in einen eigenen Ordner,
der zwischen den Läufen bleibt, damit ihr `state/` erhalten bleibt, und startet `ppuc-pinmame`.
Seine Ausgabe erscheint in einem Fenster; `Stopp` oder das Schließen des Fensters beendet es.

`Nur für diesen Lauf` im selben Dialog gibt diesem einen Lauf Diagnosen mit, als Optionen von
ppuc-pinmame: Schalter, Spulen, Lampen, Effekte, Soundbefehle oder Busfehler protokollieren, den
Schaltermonitor in der Backbox, kein Ton, oder einen Testmodus (Schalter-, Spulen-, Lampen-, GI-,
Flasher- oder LED-Strang-Test, mit `Einzeln auswählen` eins nach dem anderen) statt des Spiels.
Beim Öffnen des Dialogs ist nichts gewählt, und nichts davon kommt ins Projekt.

`Ausführen -> In Visual Pinball X spielen...` spielt ein Custom Game auf einem VPX-Tisch. Der Tisch
im Tischordner der Variante ist schon gewählt: Das Spiel wird mit seinen Packs dorthin geschrieben,
und VPX startet mit ihm. Du kannst einen anderen Tisch wählen (das Tool merkt ihn sich für die
Variante): Das Spiel kommt dann nach `ppuc/` neben ihn, mit `<tisch>.ppuc.yaml` (siehe
Exportieren). Das PPUC-Plugin von VPX muss dort aktiviert sein.

Wo `ppuc-pinmame` und Visual Pinball X liegen, steht in `Einstellungen -> Ausführen`; leer nimmt
das Tool die im PATH, und unter macOS Visual Pinball X aus Programme. ppuc-pinmame gehört nicht zum
Tool, Visual Pinball X auch nicht: Es nimmt die, die du gebaut oder installiert hast. Jeder Dialog
zum Spielen zeigt, welches, mit `Auswählen...` daneben; ein dort gewähltes Programm wird behalten,
als wäre es in den Einstellungen gesetzt, und `Spielen` wartet, bis es eins ist, das läuft. Ein *VPX-Einstellungsordner*
dort startet VPX mit `-PrefPath` darauf: eine eigene VPinballX.ini mit aktivierten PPUC-, PUP- und
AltSound-Plugins und dem PPUC-Plugin in ihrem `plugins/ppuc`, sodass die üblichen Einstellungen von
VPX bleiben, wie sie sind.

**Das Plugin installieren.** `Ausführen -> PPUC-Plugin in Visual Pinball X installieren...` bringt
das PPUC-Plugin von VPX an seinen Platz. Wähle das Plugin-Zip eines ppuc-Release
(`ppuc-vpx-plugin-<version>-<plattform>.zip`) oder die `plugin.cfg` eines entpackten. Das Tool
dann:

- kopiert das Plugin nach `plugins/ppuc` im Einstellungsordner von VPX: dem
  *VPX-Einstellungsordner* aus `Einstellungen -> Ausführen`, sonst dem üblichen von VPX
  (`~/Library/Application Support/VPinballX/10.9` unter macOS, `%APPDATA%\VPinballX\10.9` unter
  Windows, `~/.local/share/VPinballX/10.9` unter Linux)
- schaltet die Plugins PPUC, PUP und AltSound in dessen `VPinballX.ini` ein, stellt das
  Scoreboard von PPUC in den Fenstern Backglass und ScoreView an die erste Stelle
  (`Priority.PPUC_Scoreboard = 100`) und behält die alte Datei als `VPinballX.ini.bak`

Beende VPX vorher, denn es schreibt beim Beenden seine Einstellungen. Den üblichen
Einstellungsordner gibt es, sobald VPX einmal gestartet wurde; das Plugin braucht VPX 10.9 oder
neuer. Die App von VPX selbst bleibt, wie
sie ist.

Ohne das Tool macht das Plugin-Zip dasselbe mit seinem eigenen Installer: `install.command` unter
macOS, `install.bat` unter Windows, `install.sh` unter Linux.

## Öffnen

`Datei -> Öffnen...` öffnet eine Projektdatei. Es öffnet auch einen gezippten Spielordner, und
`Datei -> Spielordner importieren...` einen Spielordner auf der Festplatte (den Ordner mit
`io-boards.yaml`): Das Spiel wird importiert, und `Speichern` fragt, wohin seine Projektdatei
kommt.

Ein Import liest `io-boards.yaml`, und `game.yaml`, `ppuc.ini` und `rules/*.lua`, wenn es sie
gibt. Jede andere Datei des Ordners kommt so mit, wie sie ist, außer dem, was eine Maschine im
Betrieb schreibt (`state/` und PinMAMEs `nvram`, `cfg`, `snap` und `sta`). Ältere Spielordner
haben ihre Tilt-, Ball-Save- und `emGame`-Einstellungen in `io-boards.yaml`; sie wandern nach
`game.yaml`. Was der Import geändert hat, wird nach dem Öffnen aufgelistet.

## Mehrere Projekte

Jedes Projekt, das du öffnest, importierst oder neu anlegst, kommt zu den schon offenen dazu:
Jedes hat eine eigene Wurzel im Baum, sein Name fett. Wählst du einen Teil eines Projekts, wird
es das aktive; das Formular, `Speichern`, Rückgängig und die Probleme gehören zu diesem Projekt.
Eine Projektdatei, die schon offen ist, wird nur ausgewählt. Kopieren und Einfügen funktionieren
zwischen den Projekten.

`Datei -> Projekt schließen` (Ctrl/Cmd+W) oder `Projekt schließen` im Menü der Wurzel eines
Projekts schließt das aktive Projekt und nimmt es aus dem Baum, nachdem es nach ungespeicherten
Änderungen gefragt hat.

Die Projektdateien, die beim Beenden offen sind, öffnet das Tool beim nächsten Start wieder, das
aktive wieder aktiv. Ein importiertes oder neues Spiel, das nie gespeichert wurde, hat noch keine
Datei; beim Beenden wird gefragt, ob es gespeichert werden soll. Ein Projektordner, der nicht
mehr dort ist (in den Unterordner eines Repositorys verschoben), wird nicht wieder geöffnet; die
Statusleiste nennt ihn.

## Import aus config-tool

`Datei -> config-tool-Download importieren (.tar.gz)...` importiert jeden der beiden Downloads
von config-tool so, wie er heruntergeladen wurde, ohne ihn vorher zu entpacken:

- den Spielordner (`PPUC_Game_Folder_<game>_<uuid>.tar.gz`), importiert als Spielordner;
- den Inhalt des Spiels (`<Game>_<uuid>.tar.gz`), importiert wie unten beschrieben.

`Datei -> Öffnen...` öffnet sie auch. Der Download wird in einen temporären Ordner entpackt, der
beim Schließen des Fensters entfernt wird; speichere das Projekt vorher.

`Datei -> Aus config-tool-Content-Ordner importieren...` importiert ein Spiel aus dem bereits
entpackten Content-Export von config-tool: dem Ordner `content` mit `node`, `media` und `file`
darin (wie in den Spielordnern von `ppuc_games`). Enthält der Export mehr als ein Spiel, wähle
das, das du importieren willst: Die Exporte von config-tool haben manchmal ein anderes Spiel
mitgenommen.

Der Import macht, was der Export von config-tool gemacht hat: Anschluss-Pins werden zu GPIOs, die
ppuc-Einstellungen des Spiels werden zu `ppuc.ini` (jeder Schlüssel, mit den Standardwerten von
config-tool), und ROM, Translites, Colorization und Musik kommen dorthin, wo config-tool sie in
einem Spielordner abgelegt hat, die Musik mit ihren Titeln und Credits (siehe
[Medien](10-media.md)). Die Rollen, die config-tool Geräten gegeben hat (Trough, Tilt,
Trough-Kick, ...), werden zu den Schaltern und Spulen, die `game.yaml` nennt.
Jedes Board, jeder Schalter und jede LED behält die ID, die es in config-tool hatte.

Was der Import nicht übernehmen konnte, wird danach aufgelistet: jedes Feld, das er nicht kennt
(zum Beispiel aus einem älteren config-tool), und eine Datei, für die der Content-Export keine
Daten hat. Prüfe diese Liste, bevor du dich auf das Spiel verlässt.

## Ein Spiel exportieren

`Datei -> Exportieren...` (Ctrl/Cmd+E) schreibt nur Spielordner: kein Projekt, keine Historie. Es
fragt, was exportiert werden soll:

- **Eine Variante für die Maschine**: der Spielordner der gewählten Variante, in einen Ordner (zum
  Beispiel den Ordner `ppuc` eines USB-Sticks) oder, mit `Als Zip`, als Zip-Archiv.
- **Alle Varianten mit Startmenü**: ein Games-Ordner für `ppuc-menu`, ein Ordner je aktiver
  Variante ("dirty-harry", "dirty-harry-trinity"). Alle haben dieselbe Verkabelung; jede hat ihre
  Startmenü-Karte, und wo die Karte keinen Titel oder keine Reihenfolge hat, werden der Name der
  Variante und ihr Platz im Projekt genommen.
- **Ein Custom Game für Visual Pinball X**: wähle den Tisch (`.vpx`). Der Spielordner kommt nach
  `ppuc/` neben den Tisch, und `<tisch>.ppuc.yaml` daneben lässt das VPX-Plugin von ppuc das Spiel
  statt des ROMs des Tisches spielen. Der ROM-Name, nach dem der Tisch fragt, und die
  AltSound-Hardware sind die des Custom Games, wenn es sie setzt (ein eigener ROM-Name hält seine
  PUP- und AltSound-Packs von denen des Originals getrennt, und das Skript seines Tisches fragt nach
  diesem Namen), sonst die der Original-ROM-Variante; der Schalter der Münztür kommt von der
  Maschine. Nur Custom
  Games laufen in VPX: Dort lässt PinMAME das Original-ROM selbst laufen.
- **Ein Tischpaket**: der Tischordner der Variante (siehe Tischordner) als Zip zum Weitergeben,
  darin ein Ordner mit dem Tisch, seinem Backglass, den Packs und dem Spiel: was das Projekt
  dorthin schreibt und sonst nichts. Draußen bleiben:
  - was VPX oder eine Maschine beim Spielen geschrieben hat (`cache/`, `user/`, NVRAM, `state/`,
    Logs, `<Tisch>.info`);
  - Dateien, die das Projekt nicht kennt, etwa eine Sicherungskopie des Tischs;
  - das ROM, es gehört dem Hersteller: ein Spieler bringt es mit, wie bei jedem Tisch.

  Neben anderen Tischen entpackt, spielt es in Visual Pinball X mit dem Plugin von ppuc; eine
  Maschine lässt es mit ppuc-pinmame laufen. Das Projekt muss vorher gespeichert sein, weil die
  Tischordner neben ihm liegen.

  `Ohne Packs` lässt auch die PUP- und AltSound-Packs weg. Das Paket ist viel kleiner und reicht
  für jemanden, der an den Regeln arbeitet: Er öffnet das Zip in
  [VPX im Browser](https://ppuc.github.io/vpinball-web/) oder entpackt es für sein eigenes VPX. Das
  Spiel läuft dann ohne seine Videos und ohne AltSound.

  Tische, Backglasses und Medien stammen oft von anderen: Frag nach, bevor du sie weitergibst.

Exportierst du in einen Ordner, der das Spiel schon enthält, werden die erzeugten Dateien und die
Regeln ersetzt und alles andere, etwa das `state/` der Maschine, bleibt unberührt.

## Deaktivierte Geräte

Ein Gerät kann mit `enabled: false` abgeschaltet werden. Es bleibt im Projekt und fehlt im
Spielordner; ebenso alles auf einem Board, das abgeschaltet ist.
