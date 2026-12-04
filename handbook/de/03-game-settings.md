# Spieleinstellungen

Ein Projekt ist eine Maschine, die mehrere Spiele laufen lassen kann: das Original-ROM und Custom
Games in Lua, jedes eine **Variante**. Die Maschine ist für alle gleich: Boards, Schalter,
Ausgänge, LEDs, ihre Nummern und ihre Verkabelung. Was sich unterscheidet, gehört der Variante.

Die Einstellungen der Maschine stehen unter `Maschine` oben im Baum, je eine Seite, und `Maschine`
selbst hat die wichtigsten: Titel, Plattform, den Schalter der Münztür, die Game-On-Spule, ob die
Boards die Flipper steuern, und den seriellen Port.

## Varianten

`Varianten` im Baum listet die Spiele des Projekts. Der Eintrag einer Variante hat ihren Titel,
ihre Engine (`pinmame`, das Original-ROM, oder `script`, ein Custom Game), ihr ROM und ob das
Game-Kit geladen wird; darunter stehen ihre Seiten und ihre DIP-Schalter. Welche Seiten, hängt
davon ab, was die Variante ist:

- Ein **Original-ROM** hat `Pakete und Regeln` (seinen Teil der `ppuc.ini`: die Packs, AltSound,
  PUP, Einfärbung, die Regeln), `Medien` und seine Startmenü-Karte. Tilt und Ball Save erledigt
  das ROM selbst, deshalb sind `Tilt`, `Ball Save`, `Schaltergruppen` und `Spule-GI-Zuordnungen`
  (die den Spulennummern des ROMs folgen) etwas für Experten: Sie erscheinen mit `Alle
  Einstellungen zeigen` oder wenn auf ihnen etwas gesetzt ist.
- Ein **Custom Game** hat zuerst `Spiel ohne ROM`, seinen Spielablauf, dann `Pakete und Regeln`,
  `Medien`, die Startmenü-Karte, `Tilt` und `Ball Save`; `Schaltergruppen` nur mit `Alle
  Einstellungen zeigen` oder wenn es Gruppen hat.

Die **Startmenü-Karte** ist der Abschnitt `[Menu]` der `ppuc.ini`: Titel, Text und Bilder, die
`ppuc-menu` für das Spiel zeigt, und sein Platz unter den anderen.

Ein importiertes Spiel, ein älteres Projekt und ein neues Spiel sind eine Variante. `Variante
hinzufügen` im Menü von `Varianten` (oder des obersten Eintrags des Projekts) fügt eine weitere
hinzu, ein Custom Game. Eine Regel oder ein Effekt eines Ausgangs oder LED-Strings lässt sich mit
`Varianten` auf einige Varianten beschränken; leer gilt sie in allen.

`Datei -> Variante hinzufügen aus...` fügt dem Projekt ein weiteres Spiel derselben Maschine hinzu:
einen config-tool-Download, einen gezippten Spielordner oder eine Projektdatei, etwa das Custom
Game für eine Maschine, deren Projekt das Original-ROM enthält. Seine Variante kommt mit ihren
DIP-Schaltern, ihren Regeln und den Dateien, die das Projekt noch nicht hat (ihr ROM, ihre Packs);
die Schalter und Spulen, die ihre Einstellungen nennen, werden die des Projekts mit denselben
Nummern. Die Maschine des Projekts bleibt, wie sie ist: Wo die Verkabelung des Imports abweicht
(ein Gerät, das nur eins von beiden hat, ein Debounce, eine Leistung), wird es danach aufgelistet,
damit du es prüfen kannst. Es ist ein Schritt, den `Bearbeiten -> Rückgängig` zurücknimmt.

Speichern schreibt wie bisher den Spielordner der ersten aktiven Variante in die Projektdatei; die
Prüfungen sehen sich jede aktive Variante an. `Datei -> Exportieren...` exportiert eine Variante,
alle für das Startmenü oder ein Custom Game für Visual Pinball X
([Projektdateien](01-project-files.md)).

## Tilt, Ball Save, Spiel ohne ROM

Diese Seiten sind die Blöcke von `game.yaml`, so wie ppuc sie liest:

- `Tilt`: die Tilt- und Slam-Tilt-Schalter, die Warnungen und die Lampe, die bei einer Warnung
  blinkt. Funktioniert unter beiden Engines.
- `Ball Save`: wann und wie oft ein abgelaufener Ball zurückgegeben wird, die Drain-Schalter und
  die Spule, die ihn wieder hinauskickt. Funktioniert unter beiden Engines.
- `Spiel ohne ROM`: der Block `emGame`, für ein Spiel, das ppuc selbst ausführt (Engine `script`):
  Bälle, Spieler, Credits, der Trough und die Shooter Lane, was ein Tilt bewirkt, Replays und
  Match.

Schalter und Spulen wählst du aus Listen, nach Nummer und Name, und sie folgen, wenn sie
umnummeriert werden. Lampen sind Nummern: Eine Lampennummer kann mehrere LEDs leuchten lassen. Ein
Feld, das nicht gesetzt ist, wird nicht geschrieben, und ppuc nimmt dafür seinen eigenen
Standardwert; ein Zahlenfeld zeigt dann `(nicht gesetzt)`.

`Spiel ohne ROM` hat auch die **Namen**, unter denen die Regeln Geräte ansprechen, damit eine
Regel ein Umverdrahten übersteht: `ppuc.game.coil("knocker")`, `ppuc.game.switch("outhole")`,
`ppuc.game.lamp("shootAgain")`. `Name hinzufügen`, wähle Spule, Schalter oder Lampe, und gib den
Namen und die Nummer des Geräts an. Der Name einer Spule oder eines Schalters folgt dem Gerät, wenn
es umnummeriert wird, und verschwindet, wenn es gelöscht wird; der einer Lampe bleibt eine Nummer.

## Schaltergruppen

Schalter, nach denen die Lua-Regeln gemeinsam fragen. `Gruppe hinzufügen` fügt eine Zeile hinzu:
Benenne sie und liste ihre Schalternummern auf, durch Kommas getrennt. Eine Gruppe ohne Schalter
wird nicht geschrieben. `buttons` ist ppucs eigene Gruppe der Gehäusetasten und wird nicht
aufgelistet. Die Schalter folgen, wenn sie umnummeriert werden, und verlassen die Gruppe, wenn sie
gelöscht werden; ein deaktivierter Schalter fehlt im Spielordner in der Gruppe, mit einer Meldung,
die das sagt.

## Spule-GI-Zuordnungen

Für Williams-System-11-Spiele, die GI-Strings über eine Spule steuern: Solange die Spule an ist,
setzt ppuc den GI-String auf die Helligkeit `An`, sonst auf `Aus` (0 bis 8).

## ppuc.ini

Die Einstellungen, die ppuc-pinmame aus der `ppuc.ini` des Spielordners liest, stehen auf Seiten
nach Aufgaben. Die der Maschine:

- `Anzeigen`: welches DMD die Maschine hat, dann dessen Einstellungen, das Translite und der
  Bildschirm des virtuellen DMDs. Ein DMD zu wählen schaltet es ein und die anderen aus (ihr
  `Enabled`); `Nicht gewählt` schreibt gar kein `Enabled`, und ppucs Standardwerte gelten.
- `Ton`: die Lautstärken, die Musik, die Sprachausgabe.
- `Attract-Modus`: die Folien auf dem Backbox-Bildschirm.
- `Betrieb`: die serielle Leitung, das Timing der Boards, die Ballsuche, die Münztür, das NVRAM,
  Firmware-Updates, die Service-Werkzeuge.

Die eines Spiels stehen bei seiner Variante: `Pakete und Regeln` (die Packs des ROMs, die
Einfärbung, die Regeln, das NVRAM) und die `Startmenü-Karte`. Mit `Alle Einstellungen zeigen` ist
die ganze `ppuc.ini` der Maschine und jeder Variante auch eine eigene Seite, nach Abschnitten wie
in der Datei. Eine leer gelassene Einstellung wird nicht geschrieben, und ppuc nimmt seinen eigenen
Standardwert; der graue Text ist der Wert, den die Referenzdatei von ppuc als Beispiel angibt, und
das ist oft der Standardwert. Fahr mit der Maus über eine Einstellung, um zu sehen, was sie
bewirkt.

Eine Seite zeigt, was ein Spiel braucht und was ändert, wie es sich spielt; die fett gesetzten
Einstellungen braucht ein Spiel (das ROM, die Engine, seine Packs, das DMD). `Alle Einstellungen
zeigen` nimmt die Experteneinstellungen dazu: Pfade, die sich aus dem Spielordner ergeben, Zeiten,
Firmware-Updates, Details der Darstellung. Das Kästchen sagt, wie viele ausgeblendet sind, und das
Tool merkt sich die Wahl. Eine Einstellung mit einem Wert wird immer gezeigt.

Diagnosen gehören nicht zu einem Projekt: die Debug-Ausgaben, die Testmodi, `NoSound`,
`SwitchMonitor` und Ähnliches wählst du für einen Lauf im Dialog `Mit ppuc-pinmame spielen` (Aus dem
Tool spielen). Setzt ein Projekt trotzdem eine, etwa ein importiertes Spiel, steht sie unter `Nur
für einen Lauf`, um sie zu löschen, und die Prüfungen warnen: Gespeichert wirkt sie bei jedem Start
der Maschine.

Ein aus config-tool importiertes Spiel hat jede Einstellung geschrieben, mit den Standardwerten
von config-tool, weil config-tool sie alle geschrieben hat. Einstellungen in der Datei, die die
Referenz von ppuc nicht kennt, stehen am Ende von `Betrieb` (die der Maschine) oder `Pakete und
Regeln` (die einer Variante), unter `Nicht in ppucs Referenz`.
