# Bearbeiten

`Hilfe -> Handbuch` (F1) öffnet dieses Handbuch neben dem Fenster, bei dem Kapitel zu dem, was
gerade angezeigt wird: einer Regel, einer Tabelle, dem Spielfeld. Durchsuche es oben.

Das Fenster zeigt links jedes offene Projekt. Sein eigener Eintrag, der Name des Projekts ganz
oben, ist seine Übersicht ([Erste Schritte](01-getting-started.md)). Darunter hat ein Projekt drei
Teile:

- `Maschine`: was alle Spiele der Maschine gemeinsam haben. Ihr eigener Eintrag hat Titel,
  Plattform, Münztür und seriellen Port. Darunter kommen zuerst `Boards`, mit jedem Schalter,
  Ausgang, LED-String und jeder Matrix darauf (der Eintrag selbst zeigt die Boards als Tabelle);
  dann ihre Einstellungen nach Aufgaben (Anzeigen, Betrieb), das Spielfeld, die Verkabelung
  (`wiring.md`), die gemeinsamen Dateien und Handbuch und Quellen; dann die Attract-Folien und
  `Übersichten`: alle Teile einer Art in einer Tabelle. LEDs und Effekte stehen unter ihrem String oder
  Ausgang, Matrix-Schalter und Lampen unter ihrer Matrix.
- `Varianten`: die Spiele, die die Maschine laufen lässt, das Original-ROM und Custom Games, jedes
  mit seinen Seiten, DIP-Schaltern und Regeln ([Spiele](07-games.md),
  [Regeln](08-rules.md)), und `Übersichten` aller Regeln und DIP-Schalter.

Wähle einen Eintrag, und seine Felder stehen rechts.

## Gruppen im Baum

Die Geräte eines Boards und die LEDs eines Strings stehen unter Überschriften, eingeklappt, bis du
sie öffnest, damit ein Board mit vierzig Schaltern oder ein String mit 200 LEDs den Baum nicht
füllt:

- **An einem Board**: `Schalter`, `Schaltermatrizen`, `Ausgänge` (Spulen, Flasher, Lampen und
  Motoren gemeinsam), `LED-Strings` und `Lampenmatrizen`. Eine Überschrift gibt es nur, wenn das
  Board solche hat.
- **An einem LED-String**: zuerst `Zusatzeffekte`, dann `LEDs`, nach ihrer Position auf dem String.
- **Der Tooltip einer Überschrift** sagt, wie viele darunter stehen. Was du öffnest, bleibt beim
  Bearbeiten offen, und ein Teil, den du wählst (in einer Tabelle, aus einer Meldung), öffnet
  seine Überschrift.
- **Ohne die Art davor**: Unter `Schalter` heißt ein Schalter `15 Shooter Lane`, nicht
  `Schalter 15 Shooter Lane`; die Überschrift sagt schon, was er ist. Genauso unter `Ausgänge`,
  `LEDs` und `Zusatzeffekte`.
- **Die Nummer vorn** ist fett, damit du einen Teil zwischen den Namen an ihr findest.
- **Sortiert**, wie du es mit den zwei Knöpfen in der Leiste oben wählst, unter `Ansicht > Teile
  sortieren` oder im Rechtsklick-Menü einer Überschrift:
  - `Nach Nummer`: nach der Nummer des Teils, so ist es zu Beginn.
  - `Nach Name`: alphabetisch, nach seinem Namen.
- **Die Farbe einer LED** ist ein runder Punkt, die Farbe in einer Tabelle ein Quadrat.

## Felder

Zahlen änderst du in ihren Feldern, Optionen durch Ankreuzen, Auswahlen aus ihren Listen. Halte
die Maus über ein Feld oder seinen Namen, um zu sehen, was es bedeutet.

Ein Formular zeigt, was ein Teil braucht und was ändert, wie es arbeitet. Die fett gesetzten Namen
braucht es: das Board, den Anschluss und die Nummer eines Geräts, die Leistung und den maximalen
Puls eines Ausgangs, den Typ eines Boards. Expertenfelder (Entprellung, das Polling eines Boards,
die ROM-Geschwindigkeit einer Spule, die Priorität eines Effekts, die Zeiten der Blöcke von
game.yaml, ...) bleiben weg, bis du `Alle Einstellungen zeigen` ankreuzt; das Kästchen sagt, wie
viele ein Formular ausblendet, und das Tool merkt sich die Wahl für alle Formulare. Ein Feld mit
einem Wert wird immer gezeigt. Wo ein Feld einen anderen
Teil des Spiels nennt, bietet die Liste diese nach Nummer und Name an:

- `Board`: das Board, auf dem ein Gerät sitzt. Änderst du es, wandert das Gerät im Baum, und
  `Anschluss` bietet dann die Anschlüsse dieses Boards an.
- `Anschluss`: die Anschlüsse des Boards, die ein Gerät dieser Art nutzen kann, mit ihren
  Nummern, wie config-tool sie zählt (1 bis 25: auf einem IO_16_8_1 die Eingänge 1 bis 16, die
  Ausgänge 17 bis 24, der LED-Anschluss 25). Ein Schalter bekommt die
  Eingänge, ein Ausgang die Ausgänge (auf einem IO_16_8_1 auch die Eingänge, für wenig Leistung),
  ein LED-String den LED-Anschluss, eine Lampe auf einem Out_8x10 die Lampentreiber. Ein Anschluss,
  den ein Gerät nicht nutzen kann, wird als "hier nicht verwendbar" angezeigt.
- `Fast-Flip-Schalter` und `Stopp-Schalter`: der Schalter, der einen Ausgang direkt auf dem Board
  auslöst, und die Schalter, die ihn abschalten.

Ein Flipper richtet sich nach seinen Wicklungen:

- **Zwei Ausgänge, Kraft- und Haltewicklung** (Williams, Bally): Die Kraftwicklung hat den
  Endschalter (EOS) als Stopp-Schalter und einen maximalen Puls von 1 bis 40 ms. Die Haltewicklung
  hat beides nicht.
- **Eine Wicklung mit Haltestrom** (Stern SAM): `Haltestrom` und die Zeit, nach der er einsetzt, ein
  maximaler Puls von 0 und kein Stopp-Schalter. Ein Stopp-Schalter oder ein kurzer Puls ließe den
  Flipper bei gehaltenem Knopf fallen.

Stufen sind Prozente: `Leistung` und `Haltestrom` eines Ausgangs, die minimale und maximale
Intensität eines Effekts und die `Helligkeit` eines LED-Strings gibst du als 0 bis 100 % ein; in
den Spielordner werden sie so geschrieben, wie ppuc sie liest, als 0 bis 255 (50 % ist 128). Eine
Stufe, die du nicht änderst, behält ihren Wert.

Das Feld `Maximaler Puls` eines Ausgangs begrenzt, wie lange ein Puls dauert, das Feld `Abkühlzeit`, wie
bald der nächste kommen darf: Das Board lässt eine Spule oder einen Motor nach jedem Einschalten so
lange aus, egal was das Spiel solange verlangt, und eine Anforderung in dieser Zeit wartet auf ihr
Ende. Gib sie einer Spule, die das Spiel immer wieder auslöst, nie einer Flipperwicklung. Bei
einer Sling oder einem Bumper bestimmt sie, wie bald sein Schalter ihn wieder auslösen darf, denn
ein Kick rüttelt den Kontakt wieder zu: Bekommt eine Spule einen `Fast-Flip-Schalter`, der sie dazu
macht, schlägt das Tool 100 ms vor, auf die das Board auch ohne Wert zurückfällt; ein kleinerer
Wert wie 80 ms wird übernommen. Sie braucht die io-boards-Firmware 0.5.12; ältere Firmware
ignoriert sie.

Einen Schalter umzunummerieren ändert sonst nichts: Alles, was ihn nennt, die Fast-Flip- und
Stopp-Schalter der Ausgänge und die Schalter, die `game.yaml` nennt, folgt von selbst.

`Aktiv`, nicht angekreuzt, behält einen Teil im Projekt und lässt ihn im Spielordner weg, mit
allem, was zu ihm gehört.

Felder, für die das Tool kein eigenes Eingabefeld hat, stehen unter `Weitere Felder`, so wie sie
in der Datei stehen. Sie bleiben erhalten, und einfache Werte kannst du dort ändern.

Das Lua einer Regel bearbeitest du unter ihren Feldern, mit Farben, Vervollständigung und
Prüfungen; siehe [Regeln](08-rules.md).

## Der Typ eines Boards

Unter dem `Typ` eines Boards zeigt das Formular ein Foto eines solchen Boards: IO_16_8_1,
IO_16x8_matrix, Opto_16 oder Out_8x10. Es unterscheidet die Boards und zeigt, wo der Schalter
ADDRESS und die Anschlüsse sitzen. Ein Klick zeigt es groß zum Zoomen. Ein virtuelles Board zeigt
keins.

## Die Adresse eines Boards

Jedes Board am Bus antwortet auf seine eigene Adresse, seine `Nummer`. Auf dem Board stellst du
sie am vierfachen DIP-Schalter ADDRESS ein (Schalter 1 bis 4, ON oben). Neben `Nummer` zeichnet
das Formular diesen Schalter, wie er stehen muss, und sagt es in Worten; er folgt der Nummer,
während du sie änderst.

- **Binär:** Schalter 1 ist das niedrigste Bit, ON ist eine 1. 1 ist Schalter 1 auf ON, 2
  Schalter 2, 5 die Schalter 1 und 3.
- **0 bis 7:** Jeder Board-Typ liest nur die Schalter 1 bis 3. Schalter 4 wird nicht gelesen
  (früher schaltete er USB-Debugging ein); lass ihn auf OFF. Auch der Bus nimmt acht Boards.
- **Vor dem Einschalten einstellen:** Das Board liest seine Adresse beim Start.
- **Virtuelle Boards** (`Vom Host (nicht gebaut)`) haben keinen Schalter.

| Nummer | 1 | 2 | 3 | 4 |
| --- | --- | --- | --- | --- |
| 0 | OFF | OFF | OFF | OFF |
| 1 | ON | OFF | OFF | OFF |
| 2 | OFF | ON | OFF | OFF |
| 3 | ON | ON | OFF | OFF |
| 4 | OFF | OFF | ON | OFF |
| 5 | ON | OFF | ON | OFF |
| 6 | OFF | ON | ON | OFF |
| 7 | ON | ON | ON | OFF |

Eine Nummer ab 8 lässt sich nicht einstellen: Mit Schalter 4 auf ON antwortet das Board trotzdem
als die Nummer minus 8. Das Formular sagt es in Rot, und `Meldungen` listet es als Fehler.
Die Dokumentation von config-tool nennt 0 bis 15, aus der Zeit, als Schalter 4 noch etwas tat.
Das Verkabelungsdokument ([Verkabelung](05-wiring.md)) zeigt den Schalter für jedes Board, zum
Einstellen nach Papier.

## Zurück und vor

Die Pfeile oben im Fenster gehen wie in einem Webbrowser zurück zu dem, was vorher gezeigt wurde,
und wieder vor: ein Teil, eine Seite der Maschine oder eines Spiels oder eine Tabelle. `Ansicht -> Zurück`
und `Ansicht -> Vor` tun dasselbe (Cmd+[ und Cmd+] unter macOS, sonst Alt+Links und Alt+Rechts).
Ein zwischendurch gelöschter Teil wird übersprungen.

## Einstellungen

`Datei -> Einstellungen...` (unter macOS `PPUC Config Tool -> Einstellungen...`, Cmd+,) enthält die
Einstellungen des Tools selbst, nicht die des Spiels (und unter `Ausführen`, wo ppuc-pinmame und
Visual Pinball X liegen und welcher Spieleordner auf dem USB-Stick ist; siehe
[Projektdateien](02-project-files.md)):

- **Design**: hell, dunkel oder wie das Betriebssystem. Es wechselt sofort.
- **Sprache**: Das Tool spricht die Sprache des Betriebssystems, wenn es sie hat (Englisch,
  Deutsch), sonst Englisch; hier wählst du eine andere. Sie wechselt beim nächsten Start. Dieses
  Handbuch gibt es auf Englisch und Deutsch; die Meldungen der Prüfungen und die Beschreibungen
  der `ppuc.ini`-Einstellungen sind Englisch.

## Kopieren und Einfügen

`Bearbeiten -> Kopieren` (Ctrl/Cmd+C) kopiert den im Baum gewählten Teil oder die in einer Tabelle
markierten Zeilen, mit allem, was dazugehört, so wie Löschen es mitnehmen würde: ein Board mit
seinen Schaltern, Ausgängen (und deren Effekten), LED-Strings (und deren LEDs und Effekten) und
Matrizen. `Bearbeiten -> Einfügen` (Ctrl/Cmd+V) fügt es in dieses Spiel ein oder in ein anderes,
das in einem zweiten Fenster offen ist:

- Ein Teil, der zu etwas gehört, kommt auf das, was gewählt ist: Schalter auf das gewählte Board
  (oder das Board des gewählten Schalters), LEDs auf den gewählten LED-String. Ist nichts Passendes
  gewählt, kommt er zurück auf das, zu dem er gehörte, wenn dieses Spiel es hat.
- Nummern, Anschlüsse und LED-Positionen, die belegt sind, werden zu den nächsten freien; ein
  eingefügtes Board bekommt eine eigene Board-Nummer.
- Verweise zwischen den kopierten Teilen folgen ihnen (der Fast-Flip-Schalter eines Ausgangs, der
  mit ihm kopiert wurde). Ein Verweis auf einen Teil, den dieses Spiel nicht hat, wird weggelassen,
  und das Tool sagt es dir.

`Bearbeiten -> Duplizieren` (Ctrl/Cmd+D) ist Kopieren und Einfügen in einem, dort, wo das Original
ist. Jedes davon ist ein Schritt für `Bearbeiten -> Rückgängig`. In einem Textfeld kopieren und
fügen die Tasten wie gewohnt Text ein.


## LED-Positionen zählen ab 1

Der Platz einer LED auf ihrem String wird im Tool überall ab 1 gezählt: im Formular unter
`Position im String`, in der LED-Tabelle, bei `Segmente`, `GI-Reihe hinzufügen...`, in den
Meldungen und in `wiring.md`. Die erste LED nach dem Board ist 1. io-boards.yaml zählt ab 0, wie
das Board: Das Tool schreibt die Position um eins kleiner, so wie es für die angezeigte
Anschlussbezeichnung eines Ports den GPIO schreibt, und liest sie um eins größer zurück.

## Reihen von LEDs und die Reihenfolge von Regeln und Folien

Rechtsklick auf einen LED-String für `GI-Reihe hinzufügen...`: eine Reihe von LEDs in einem
Schritt, jede Position von der ersten bis zur letzten, jede nach ihrer Position benannt ("GI 12", gezählt ab 1),
mit einer GI-String-Nummer, Farbe und Rolle. Eine Reihe über eine Position, die schon eine andere
LED hat, wird abgelehnt; der String wächst, wenn die Reihe über sein Ende hinausgeht.

Rechtsklick auf `Zusatzeffekte` oder `Spielregeln` einer Variante, oder auf `Folien`, für `Reihenfolge...`: Zieh sie in die Reihenfolge, in der
sie geladen oder gezeigt werden.

## Hinzufügen und Löschen

Rechtsklick in den Baum: Ein Board bietet an, einen Schalter, einen Ausgang, einen LED-String oder
eine Matrix hinzuzufügen; ein LED-String eine LED oder einen Effekt; das Spiel ein Board, einen
DIP-Schalter oder eine Regel. Eine Überschrift an einem Board fügt hinzu, was sie auflistet:
`Schalter` einen Schalter, `Ausgänge` einen Ausgang. Ein neuer Teil bekommt die nächste freie Nummer und
den ersten freien Anschluss seiner Art, und eine neue Spule eine maximale Pulszeit, damit er von
Anfang an gültig ist.

`Löschen` (oder die Entf-Taste im Baum) entfernt einen Teil mit allem, was zu ihm gehört, nach
einer Rückfrage: ein Board mit dem, was darauf ist, einen String mit seinen LEDs. Listen, die
einen entfernten Schalter nannten, verlieren ihn.

## Rückgängig

`Bearbeiten -> Rückgängig` und `Wiederholen` nehmen jede Änderung zurück, auch Hinzufügen und
Löschen. Tippen in ein Feld ist ein Schritt. Speichern beendet die Historie nicht; machst du über
ein Speichern hinaus etwas rückgängig, ist das Spiel wieder als geändert markiert.

## Meldungen

Das Feld `Meldungen` listet auf, was mit dem Spiel nicht stimmt, sobald es so ist: ein Schalter
auf einem Ausgang, zwei Teile an einem Anschluss, zwei Schalter mit einer Nummer, eine Spule, die
durch nichts gestoppt wird, eine Flipper-Kraftwicklung ohne maximale Pulszeit von 1 bis 40 ms,
eine Matrix mit Zeilen, die ihr Board nicht abfragen kann, eine LED hinter dem Ende ihres
Strings. Fehlende Sicherheitseinstellungen sind Warnungen: eine Sling oder ein Bumper ohne
Abkühlzeit oder Kick-Länge, ein Motor ohne maximale Pulszeit, eine Flasher-Lampe an einem
Ausgang ohne sie (das Board schaltet sie nach 1000 ms ab). Fehler sind, was die Maschine ablehnt oder was sie beschädigen kann; Warnungen
funktionieren, aber wahrscheinlich nicht wie gemeint. Ein Teil mit einem Fehler ist im Baum rot,
und das Feld, das du dir ansehen solltest, ist in seinem Formular markiert; eine Meldung der
Maschine oder einer Variante steht auf der Seite, die ihr Feld hat. Jede Meldung ist ein
Link: Ein Klick führt dorthin, wo sie behoben wird, zum Teil oder zur Seite mit dem Feld (die Seite
einer Variante, `Betrieb` der Maschine für eine `ppuc.ini`-Einstellung, ...), und setzt den
Cursor in das Feld. Ist dieses Feld oder diese Seite etwas für Experten, wird `Alle Einstellungen
zeigen` eingeschaltet.

Ein Spiel mit Fehlern zu exportieren fragt vorher nach.
