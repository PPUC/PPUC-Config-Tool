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

## Ausführen

Eine Maschine führt die Projektdatei so aus, wie sie ist: Kopiere `flash.ppuc` in den Spieleordner
des Sticks (`ppuc-menu` listet sie als Spiel) oder starte `ppuc-pinmame --game flash.ppuc`. ppuc
entpackt den Spielordner daneben, in einen versteckten Ordner `.flash.ppuc.game/`, und startet
diesen; der Projektteil bleibt in der Datei. Kopierst du eine neue Version über die alte, bleibt
erhalten, was die Maschine im Betrieb geschrieben hat (Highscores, Einstellungen, PinMAMEs
Speicher): ppuc ersetzt nur, was sich im Paket geändert hat.
`Datei -> Spiel in Ordner exportieren` und `Spiel als Zip exportieren` gibt es weiterhin, für eine
Maschine mit älterem ppuc und für einen Spielordner ohne das Projekt.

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
Datei; beim Beenden wird gefragt, ob es gespeichert werden soll.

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
[Medien](06-media.md)). Die Rollen, die config-tool Geräten gegeben hat (Trough, Tilt,
Trough-Kick, ...), werden zu den Schaltern und Spulen, die `game.yaml` nennt.
Jedes Board, jeder Schalter und jede LED behält die ID, die es in config-tool hatte.

Was der Import nicht übernehmen konnte, wird danach aufgelistet: jedes Feld, das er nicht kennt
(zum Beispiel aus einem älteren config-tool), und eine Datei, für die der Content-Export keine
Daten hat. Prüfe diese Liste, bevor du dich auf das Spiel verlässt.

## Ein Spiel exportieren

`Datei -> Spiel in Ordner exportieren...` schreibt nur den Spielordner, zum Beispiel in den Ordner
`ppuc` eines USB-Sticks: kein Projekt, keine Historie. Exportierst du in einen Ordner, der das
Spiel schon enthält, werden die erzeugten Dateien und die Regeln ersetzt und alles andere, etwa
das `state/` der Maschine, bleibt unberührt. `Datei -> Spiel als Zip exportieren...` schreibt
dasselbe als Zip-Archiv.

## Deaktivierte Geräte

Ein Gerät kann mit `enabled: false` abgeschaltet werden. Es bleibt im Projekt und fehlt im
Spielordner; ebenso alles auf einem Board, das abgeschaltet ist.
