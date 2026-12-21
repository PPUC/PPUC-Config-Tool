# Spiele

Ein Projekt ist eine Maschine, die mehrere Spiele laufen lassen kann: das Original-ROM und Custom
Games in Lua, jedes eine **Variante**. Die Maschine ist für alle gleich: Boards, Schalter,
Ausgänge, LEDs, ihre Nummern und ihre Verkabelung. Was sich unterscheidet, gehört der Variante.

## Varianten

`Varianten` im Baum listet die Spiele des Projekts. Der Eintrag einer Variante hat ihren Titel,
ihre Engine (`pinmame`, das Original-ROM, oder `script`, ein Custom Game), ihr ROM und ob das
Game-Kit geladen wird; darunter stehen ihre Seiten und ihre DIP-Schalter. Welche Seiten, hängt
davon ab, was die Variante ist:

- Ein **Original-ROM** hat `Pakete und Regeln` (seinen Teil der `ppuc.ini`: die Packs, AltSound,
  PUP, Einfärbung, die Regeln), `Anzeigen`, `Ton`, `Attract-Modus`, `Medien` und seine
  Startmenü-Karte. Tilt und Ball Save erledigt
  das ROM selbst, deshalb sind `Tilt`, `Ball Save`, `Schaltergruppen` und `Spule-GI-Zuordnungen`
  (die den Spulennummern des ROMs folgen) etwas für Experten: Sie erscheinen mit `Alle
  Einstellungen zeigen` oder wenn auf ihnen etwas gesetzt ist.
- Ein **Custom Game** hat zuerst `Spiel ohne ROM`, seinen Spielablauf, dann `Pakete und Regeln`,
  `Anzeigen`, `Scoreboard`, `Ton`, `Attract-Modus`, `Medien`, die Startmenü-Karte, `Tilt` und `Ball Save`; `Schaltergruppen` nur mit `Alle
  Einstellungen zeigen` oder wenn es Gruppen hat.

Die **Startmenü-Karte** ist der Abschnitt `[Menu]` der `ppuc.ini`: Titel, Text und Bilder, die
`ppuc-menu` für das Spiel zeigt, und sein Platz unter den anderen.

Wie ein Spiel klingt und wie es auf Spieler wartet, gehört dem Spiel, nicht der Maschine:

- **`Ton`**: die Lautstärken (`[Audio]`), die Pause zwischen Songs, die Sprachausgabe
  (`[Speech]`). Die Abtastrate der Soundkarte bleibt bei der Maschine, auf ihrer Seite `Betrieb`.
- **`Attract-Modus`**: `[Attract]`, wann die Folien beginnen, wie lange jede stehen bleibt, die
  Tasten, die durch sie blättern.
- **`Medien`**: die Translites, die Musik und die Packs ([Medien](10-media.md)).

Ein Projekt aus der Zeit, als sie noch der Maschine gehörten, öffnet mit den Werten der Maschine in
jeder Variante; was eine Variante selbst gesetzt hatte, behält sie.

Ein importiertes Spiel, ein älteres Projekt und ein neues Spiel sind eine Variante. `Variante
hinzufügen` im Menü von `Varianten` (oder des obersten Eintrags des Projekts) fügt eine weitere
hinzu, ein Custom Game. Eine Regel, eine Folie oder ein Effekt eines Ausgangs oder
LED-Strings lässt sich mit `Varianten` auf einige Varianten beschränken; leer gilt sie in allen.

Die Nummern sind die der Maschine: jede Variante schaltet eine LED über ihre `Nummer`, die Lampe
des ROMs. Wo das ROM zwei Geräte über eine Lampe schaltet (bei Dirty Harry die beiden oberen Jets
über Lampe 84), kann ein Custom Game sie getrennt leuchten lassen: Gib einer davon eine
`Variantennummer`, eine Lampe, die das ROM nie schaltet (bei WPC über 88), und hake das Custom Game
in `Variantennummer in` an. Die `io-boards.yaml` dieser Variante hat die LED unter ihrer
Variantennummer, ihre Regeln schalten sie mit `ppuc.setLamp`; jede andere Variante behält die
`Nummer`. Beide Felder sind unter den Expertenfeldern der LED; eines ohne das andere ist eine
Warnung.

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
([Projektdateien](02-project-files.md)).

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

### Kit-Add-ons

Die eigene Seite eines Custom Games hat den Kasten `Kit-Add-ons`. Ein Add-on ist Lua auf dem
Game-Kit von PPUC, das ein Spiel in seinem Ordner mitbringt (`addons/<Name>/`, mit seiner
`addon.yaml`: Name, Version, Autor, Lizenz, das Kit, das es braucht), geschrieben von PPUC (die
Videomodus-Spiele, `video`, aus ppucs `lua/addons/`) oder von anderen; ppuc liefert das Kit ohne
sie aus. `Aus Ordner hinzufügen...` oder `Aus Zip hinzufügen...` holt eines ins Projekt, oder
ersetzt nach einer Rückfrage das gleichnamige des Projekts durch diese Version; eines, das ein
neueres Kit braucht als das neben dem `ppuc-pinmame` aus Einstellungen -> Ausführen, wird
abgelehnt. Das Projekt hält jedes Add-on einmal, unter seinen eigenen Dateien
(`project/media/addons/<Name>/`); eine Variante nutzt die angehakten, und jedes Speichern und jeder
Export kopiert sie in ihren Spielordner und ihr Tischpaket. `Entfernen` nimmt eines aus dem Projekt,
sobald keine Variante es nutzt. Eine Variante, die ein Add-on nennt, das das Projekt nicht hat, steht
unter Probleme.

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

## Pakete und Regeln

Der Teil der `ppuc.ini`, der einer Variante gehört: ob ihre Packs, ihre Einfärbung und ihre Regeln
benutzt werden, und deren Einstellungen. Die Schalter ergeben sich aus dem, was die Variante hat:
ein AltSound-Pack schaltet `AltSound` ein, ein PUP-Pack `PUP`, eine Einfärbung
(`pinmame/altcolor/`) `AltColor`, ein Backglass (`.directb2s`) `B2S`, eine eingeschaltete Regel
`Rules`. Der erste Eintrag jeder Liste sagt, was das Tool schreibt, wenn sie nicht gesetzt ist
(`automatisch: true, die Variante hat ein AltSound-Pack` oder `automatisch: nicht geschrieben, kein
AltSound-Pack`); wähle `true` oder `false` nur, um das zu übersteuern. Was das Projekt setzt,
gewinnt, auch `false`.

`Scorbit` ergibt sich aus nichts: Eingeschaltet lädt ppuc das Plugin von Scorbit, das ROM,
Spielspeicher und DMD an den Scorbit VPX Helper (Scorbit Desktop) auf demselben Rechner gibt, der
die Punkte erfasst. Es braucht eine Variante mit ROM und den Helper; ppuc selbst sendet nichts.

## Anzeigen

Was ein Spiel von den Displays der Maschine nutzt. Die Maschine sagt, was angeschlossen ist
([Maschine](04-machine.md)); jedes Spiel sagt, was es davon nutzt und wie:

- `Die DMDs der Maschine, die dieses Spiel nutzt`: jedes an der Maschine angeschlossene DMD,
  genutzt, außer das Kästchen ist leer (das eigene `[<DMD>] Enabled = 0` des Spiels, über das der
  Maschine gelegt).
- `Der Backbox-Bildschirm`: `Ein virtuelles DMD darauf zeigen` für ein Spiel, dessen DMD auf dem
  Bildschirm gezeichnet wird, wie ein Original-ROM an einer Maschine mit LCD in der Backbox;
  seine Lage und sein Aussehen (Bildschirm, Größe, Darstellung) darunter. Ein Custom Game zeigt
  dort stattdessen sein Scoreboard: Die Seite sagt, ob das Spiel eins hat
  (`scoreboard/scoreboard.yaml`, auf seiner Seite Medien). Was der Bildschirm sonst zeigt, das
  Translite, ein B2S-Backglass oder PUP-Videos, ergibt sich aus den Dateien des Spiels.

Dirty Harry an einer Maschine mit LCD zum Beispiel: Das Original-ROM zeigt ein virtuelles DMD auf
dem Bildschirm, mit seiner Serum-Einfärbung als Pack ([Medien](10-media.md)); Trinity, das Custom
Game, zeigt kein virtuelles DMD, sondern sein Scoreboard.

## Scoreboard

Der eigene Vollbildschirm eines Custom Games in der Backbox (ppucs HANDBOOK, „The scoreboard“):
ein Rahmen, die Punkte, die Schilder des Spiels und die Szenenvideos in einem Fenster. Seine Seite
zeigt es so, wie ppuc es zeichnet, mit ppucs eigenem `ppuc-scoreboard-preview` (neben
ppuc-pinmame, Einstellungen -> Ausführen, oder im PATH gefunden), sodass du siehst, was die Backbox
zeigt:

- `So zeichnet ppuc es`: die Vorschau, wie ein Bild zu zoomen und zu verschieben. Hier
  ausgedacht, nie gespeichert: die Spieler und wer am Zug ist, der Ball, `Spiel vorbei` (Attract),
  `Freispiel`, eine Sprache aus den Übersetzungen des Layouts und ein Callout an einer seiner
  Stellen. `Vollbild` zeigt sie über einen ganzen Bildschirm, in dessen Größe gezeichnet; bei
  mehreren Bildschirmen wählt sein Menü einen (den der Backbox). Escape oder ein Klick schließt
  sie.
- `Werte, die die Regeln setzen`: jedes `{value.NAME}`, das das Layout zeigt (und jedes `unless:`,
  das ein Feld ausblendet), die Regeln, die es setzen (`kit.scoreboard.set("NAME", …)`,
  `ppuc.scoreboardSet`), oder das Spiel-Kit, und ein Text für die Vorschau. Ein Wert, den keine
  Regel wörtlich nennt, ist markiert: Eine Regel setzt seinen Namen vielleicht erst zur Laufzeit
  zusammen, oder nichts setzt ihn, und das Feld bleibt leer.
- `Spieler- und Ballvariablen`: `{player.NAME}`, `{ball.NAME}` und die Quellen der Icons, mit
  Zahlen für die Vorschau.
- `Dateien`: die Größe, die Felder und die Dateien, die das Layout nennt (Rahmen, Leerlaufbild,
  Schrift, die Bilder der Icons); eine fehlende ist ein Fehler unter Meldungen. `scoreboard.yaml
  bearbeiten …` bearbeitet das Layout im Tool: `Übernehmen` ist ein Schritt zum Rückgängigmachen
  und zeichnet es neu. `Dateien …` führt zur Medien-Seite des Spiels, für die Bilder und die
  Schrift.

Die Einstellungen der Maschine stehen in [Maschine](04-machine.md).
