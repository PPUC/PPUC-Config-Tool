# Maschine

Ein Projekt ist eine Maschine, die mehrere Spiele laufen lassen kann ([Spiele](07-games.md)). Die
Maschine ist für alle gleich: die Plattform, die Boards, Schalter, Ausgänge und LEDs mit ihren
Nummern und ihrer Verkabelung, die Anzeigen, die Soundkarte und wie die Maschine läuft. Wie ein
Spiel klingt, sein Attract-Modus und seine Medien gehören dem Spiel ([Spiele](07-games.md)).

`Maschine` oben im Baum hat selbst die wichtigsten Einstellungen: Titel, Plattform, den Schalter
der Münztür, die Game-On-Spule, ob die Boards die Flipper steuern, und den seriellen Port.
Darunter stehen `Boards`, die Boards mit allem darauf ([Verkabelung](05-wiring.md),
[Spielfeld](06-playfield.md)), dann ihre Seiten und die Attract-Folien ([Folien](11-slides.md)), jede in allen
Spielen, sofern sie keine nennt.

## Plattform und Nummern

Ein Schalter, eine Spule oder eine Lampe hat die Nummer, unter der PinMAME und die VPX-Skripte
(`WPC.vbs`, `sam.vbs`, `s6.vbs` …) sie kennen, nicht immer die der Anleitung. `Plattform` sagt,
welches System es ist:

| Plattform | Maschinen | Game-On-Spule | Nummer in der Schaltermatrix |
| --- | --- | --- | --- |
| WPC | Williams/Bally WPC | 31 | Spalte x 10 + Zeile |
| DE | Data East | 23 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| SYS3 | Williams System 3 | 23 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| SYS4 | Williams System 4 | 23 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| SYS6 | Williams System 6 | 23 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| SYS7 | Williams System 7 | 25 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| SYS11 | Williams System 11 | 23 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| BALLY35 | Bally AS-2518 | 19 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| BALLY6803 | Bally 6803 | 19 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| STERN | Stern MPU-100/200 | 19 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| NUOVA | Nuova Bell | 19 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| HANKIN | Hankin | 19 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| GAMEPLAN | Game Plan | 16 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| ATARI2 | Atari Generation 2 | 16 | (Spalte - 1) x 8 + Zeile - 1, 0 bis 63 |
| ALVING | Alvin G. | 27 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| SPINBALL | Spinball | 25 oder 5 | die Schalternummer der Anleitung, 30 bis 97 |
| TAITO | Taito do Brasil | 18 | Zeile x 10 + Spalte - 1 |
| PLAYMATIC1 | Playmatic, erste Generation | 17 | (Spalte - 1) x 10 + Zeile |
| PLAYMATIC2 | Playmatic, zweite Generation | 8 | (Spalte - 1) x 10 + Zeile |
| PLAYMATIC4 | Playmatic, vierte Generation | 1 | (Spalte - 1) x 10 + Zeile |
| ZAC1 | Zaccaria, erste Generation | 33 | (Spalte - 1) x 8 + Zeile - 1, 0 bis 63 |
| ZAC2 | Zaccaria, zweite Generation | 33 | (Spalte - 1) x 8 + Zeile - 1, 0 bis 63 |
| INDER1 | Inder, 1979 und 1980 | 9 | (Spalte + 2) x 10 + Zeile - 1, ab 30 |
| INDER2 | Inder, ab 1985 | 5 | (Spalte + 4) x 10 + Zeile - 1, ab 50 |
| PEYPER | Peyper, Sonic, Video Dens | 30 | (Spalte - 1) x 10 + Zeile - 1, ab 0 |
| MAC | MAC | 33 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| CICPLAY | CICPlay | 9 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| LTD3 | LTD System III | 17 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| WHITESTAR | Sega/Stern Whitestar | 15 oder 48 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| SAM | Stern SAM | 33 | (Spalte - 1) x 8 + Zeile, 1 bis 64 |
| SPIKE1 | Stern SPIKE 1 | 33 | die Schalternummer der Anleitung, nichts umgerechnet |
| GTS1 | Gottlieb System 1 | 17 | Zeile x 10 + Spalte - 1 |
| GTS80 | Gottlieb System 80 | 10 | Zeile x 10 + Spalte - 1 |
| GTS3 | Gottlieb System 3 | 32 | Strobe x 10 + Return, beide ab 0 |
| CAPCOM | Capcom | 51 | Spalte x 8 + Zeile + 8, daneben das Cabinet 1 bis 8 |

- **Game-On-Spule:** Sie steht in keiner Anleitung; PinMAME schaltet sie ein, solange ein Spiel
  läuft. Die Wahl der Plattform setzt sie, außer du hattest eine eigene Nummer eingetragen. Vor
  einer anderen wird bei einem ROM-Spiel gewarnt: Die Spulenspannung bliebe aus.
- **Spulen ohne Spiel:** Solange die Game-On-Spule aus ist, sperren die Boards jede Spule. Auch dann
  werfen ROMs Kugeln aus: nach dem Spiel aus einem Lock oder in den Trough. Deshalb braucht jede
  Spule, die das ROM selbst auslöst, `Läuft ohne Spiel` (ein Expertenfeld). Der Assistent setzt es.
  Flipper, Slings und Bumper bekommen es nicht. Die offene Münztür schaltet alle ab.
- **Die Game-On-Spule einer SAM** gibt es nur bei ROM-Versionen, die PinMAME kennt. Star Trek
  braucht `st_161h`, `st_162` oder `st_162h`.
- **Whitestar und Capcom** haben dieselbe Grenze: PinMAME kennt die Game-On-Spule nur bei einigen
  ROM-Versionen. Bei Capcom sind das `pmv112`, `pmv112r`, `abv106`, `bsv103`, `ffv104`, `bbb109`
  und `kpb105`.
- **Whitestar:** 15; 48 bei den wenigen Spielen mit eigener Flipper-Technik (`sega2.vbs`:
  Apollo 13, GoldenEye).
- **Cabinet-Schalter** neben der Matrix sind in PinMAME 0 und kleiner: Back einer SAM ist -3,
  Minus -2, Plus -1, Select 0, Slam Tilt -6, Tilt -7. Trage sie so ein. Der Hinweis über der
  `Nummer` eines Schalters zeigt die Liste der Plattform, auch die Flippertasten.
- **Flippertasten** bekommen die Nummern aus dem Hinweis (82 und 84 bei den meisten Plattformen),
  nicht die der Schaltermatrix in der Anleitung. PinMAME kopiert sie auf die Schalter, die das ROM
  liest, und überschreibt, was dort ankommt.
- **Nuova Bell** baute auf der Hardware von Bally: `NUOVA` hat dieselben Nummern wie `BALLY35`. Ein
  Spiel mit `BALLY35` kann so bleiben.
- **Hankin** hat die Zeilen eines Bally in umgekehrter Reihenfolge, deshalb ist das Cabinet anders:
  Tilt 2, Start 3, Slam Tilt 9, Münze 16.
- **Spinball:** 25; Bushido hat 5.
- **Atari:** `ATARI2` ist nur die zweite Generation (Superman, Hercules, Road Runner). Für die erste
  kennt PinMAME keine Game-On-Spule.
- **Taito do Brasil:** nicht für den Mr. Black mit Z80 (`mrblkz80`), der andere Nummern hat. Das ROM
  braucht keine Flippertasten: Gib ihnen eine eigene Nummer von 200 bis 239.
- **Playmatic** hat je Generation eine Plattform:
  - `PLAYMATIC1`: Space Gambler bis Party (1978 und 1979), Third World und Night Fever von Sonic.
  - `PLAYMATIC2`: Antar bis Mad Race, Storm von Sonic.
  - `PLAYMATIC4`: Nautilus und später, Flashman, Terrific Lake, Rider's Surf, Iron Balls.
  - Spain 82 und Meg-Aaton sind die dritte Generation, deren Game-On-Spule nicht bekannt ist.
  - Mit `PLAYMATIC2` und `PLAYMATIC4` bleiben die Flipper nach Spielende oder Tilt 0,2 Sekunden
    länger aktiv. PinMAME meldet die Game-On-Spule mit Lücken, die ppuc überbrücken muss.
- **Zaccaria** hat zwei Plattformen:
  - `ZAC1`: Winter Sports bis Locomotion (1978 bis 1981).
  - `ZAC2`: Soccer Kings und später (ab 1982).
  - Die Maschinen haben keine Game-On-Spule. ppuc bildet die Nummer 33 aus dem, was das ROM tut.
    Die 33 ist deshalb für eine eigene Spule nicht frei.
- **Inder** hat zwei Plattformen:
  - `INDER1`: Centaur, Topaz und Skate Board (1979 und 1980).
  - `INDER2`: Brave Team und später (ab 1985). Die Flipper bleiben nach Spielende oder Tilt 0,2
    Sekunden länger aktiv, wie bei den späteren Playmatics.
- **Peyper:** `PEYPER` gilt auch für die Spiele von Sonic ab 1985 (Odin De Luxe, Gamatron,
  Solar Wars, Pole Position, Star Wars, Hang-On) und für Ator von Video Dens. Nicht für Sir
  Lancelot, der andere Hardware hat.
- **MAC und CICPlay** sind zwei Plattformen, Tilt und Slam Tilt liegen umgekehrt. Bei einem MAC läuft
  ein Spiel, solange seine Spulen 9 und 15 beide an sind. ppuc bildet daraus die Nummer 33. Die 33
  ist deshalb für eine eigene Spule nicht frei.
- **LTD:** `LTD3` ist nur das System III (bis zu Cowboy Eight Ball für drei Spieler und Zephy). Beim
  System 4 steuert das ROM die Flipper selbst, und PinMAME kennt keine Game-On-Spule.
- **Gottlieb System 80, Spinball und Playmatic:** Manche Tasten neben der Matrix haben hier eine andere Nummer
  als im VPX-Skript, zum Beispiel der Slam Tilt eines System 80 die 69 statt -1. ppuc erreicht sie
  nur unter der Nummer aus dem Hinweis. Das gilt auch für die Flippertasten von `INDER1` (131 und
  133) und `PEYPER` (101 und 103).
- **Lampen** zählen (Spalte - 1) x 8 + Zeile ab 1. WPC hat Spalte x 10 + Zeile, SPIKE 1 die Nummer
  der Anleitung. Gottlieb zählt ab 0: System 80 fortlaufend, System 3 Strobe x 10 + Return.
  Taito do Brasil hat Strobe x 10 + Leitung, ab 0.
- **Im Spielordner** sind die Cabinet-Schalter 240 (0), 241 (-1), 242 (-2) … 255 (-15), so auch in
  den Regeln und im Log von ppuc. Ein Projekt darf beides enthalten; -3 und 243 sind derselbe
  Schalter.
- **Eigene Schalter**, die das ROM nie sieht: 200 bis 239. Liest das ROM einer Plattform keinen
  Münztürschalter, bekommt ein an ein Board angeschlossener Türschalter eine dieser Nummern.

## Originale Lampenmatrix

Ein Board vom Typ Out_8x10 treibt die eigene Lampenmatrix der Maschine. Seine 8 Ausgänge `Hi` sind
die Spalten mit der Versorgung, seine 10 Ausgänge `Lo` die Zeilen gegen Masse.

- **Position:** Spalte x Zeilen + Zeile, ab 0. Das Tool trägt sie aus der Lampennummer ein, auch
  wenn sich die Nummer oder die Zeilenzahl der Matrix ändert.
- **`Spalten`** sagt, an welchem Ende des Boards die erste Spalte der Maschine ist, das gelb-braune
  Kabel:
  - `Von Hi_8 (Anschluss 18) bis Hi_1`: der eigene Stecker der Maschine in der Buchse des Boards,
    bei einer Stern SAM oder WPC. Für diese beiden schlägt das Tool es vor.
  - `Von Hi_1 (Anschluss 11) bis Hi_8`: die Spalten einzeln in dieser Reihenfolge angeschlossen.
  - Die Lampen folgen, wenn du es änderst.
- **Stern SAM und Whitestar** haben 10 Zeilen und zählen an ihnen entlang: Die Lampen 1 bis 8 sind
  die erste Zeile. Mit den Spalten ab Hi_8 ist Lampe 1 an Position 70, Lampe 8 an 0, Lampe 9 an 71.
- **WPC, Williams System 3 bis 11 und Data East** haben 8 Zeilen und zählen an den Spalten entlang.
- **Andere Plattformen:** Trag die Position selbst ein, nach der Lampenmatrix im Handbuch.
- **Eine eigene Position** bleibt, wenn sich die Nummer ändert, für eine anders verdrahtete Matrix.
  Eine Warnung sagt, wie viele Lampen nicht dort sind, wo ihre Nummer sie hinsetzt.
- **Gespiegelte Lampen:** Leuchtet Lampe 24 statt 17 und 23 statt 18, ist bei `Spalten` das falsche
  Ende gewählt.
- **`Positionen aus den Nummern`** unter den Einstellungen der Matrix setzt alle ihre Lampen auf
  einmal an ihren Platz, für ein Projekt von vorher.

Das gilt nur für die Kabel der originalen Matrix. Eine LED an einem Strang hat ihren Platz am
Strang, eine Lampe an einem eigenen Ausgang ihren Anschluss.

## GI an Ausgängen

Eine GI aus Glühlampen oder einem einfachen LED-Streifen hängt an einem gewöhnlichen Ausgang, nicht
an einem LED-String. So ein Ausgang hat den Typ `gi`:

- **Nummer:** der GI-String, dem er folgt, 1 bis 5.
  - Stern SAM und Whitestar haben ein Relais für die ganze GI: String 1.
  - Eine WPC hat fünf Strings.
  - Überall sonst ist String 1 immer an.
- **Mehrere Stromkreise:** Gib jedem einen eigenen Ausgang mit derselben Nummer. Sie schalten
  gemeinsam.
- **Leistung:** wie hell die GI ist. Ein Ausgang ist an oder aus; das Dimmen einer WPC braucht
  LED-Strings.
- **Gleichstrom:** Ein Board kann den Wechselstrom nicht schalten, mit dem der Trafo einer Maschine
  ihre GI versorgt. Nimm eine Gleichspannungsquelle.

## RGB-Inserts und Lampen über 255

Neuere Maschinen beleuchten manche Inserts mit einer RGB-LED: Das ROM steuert sie mit drei Lampen,
je eine für Rot, Grün und Blau. Eine Stern SAM hat für ihre LED-Boards die Nummern ab 81; die
Rampen von Tron sind 101, 102, 103 und 104, 105, 106.

**Eine LED, die drei Lampen mischt:** Wähle die LED auf ihrem String und fülle aus:

- `Rot von Lampe`: die Lampe, die das Rot schaltet. Dann erscheinen die beiden anderen, und
  `Nummer` und `Farbe` verschwinden: Sie gelten nicht.
- `Grün von Lampe` und `Blau von Lampe`: die beiden anderen.

Jede Farbe ist an oder aus wie ihre Lampe, die LED zeigt also acht Farben.

**`Mischfarben`** ist für Inserts, die auch Orange, Rosa oder Türkis zeigen. Dann ergeben die Stufen,
die das ROM den drei Lampen gibt, die Farbe, in vier Schritten je Lampe:

- **An und Aus** bleiben so schnell wie bei jeder Lampe. Ein Insert, der ausgeht, wartet nie auf
  eine Farbe.
- **Jeder Farbwechsel** ist eine kurze eigene Nachricht. Im Spiel sind es wenige; in einem bunten
  Attract Mode kommen manche Farben einige Zehntelsekunden später.
- **Wie hell** eine Farbe ist, ändert sich nicht: Blendet das ROM einen Insert, schaltet er um.
- **Firmware 0.5.11** oder neuer braucht jedes Board der Maschine.
- **Er zählt als eine Lampe**, nicht als drei, bei den 256, die eine Maschine haben darf.

- **Zurück:** Leere `Rot von Lampe` und die beiden anderen; Nummer und Farbe sind wieder da.
- **Firmware 0.5.16** oder neuer braucht das Board einer LED ohne Mischfarben. Mit einer älteren
  bleibt sie dunkel.
  `Ausführen -> Boards...` sagt es.
- **`ppuc.setLampColor`** in einer Regel ändert eine solche LED nicht: Ihre Lampen sind ihre Farbe.
- **Der Lampentest** zeigt die drei Lampen nacheinander.

**Lampen über 255** (eine Star Trek LE geht bis 339) trägst du ein, wie sie sind. Die Nummer bleibt
im Projekt, in den Regeln und im Log gleich und braucht keine neue Firmware.

- **Höchstens 256 Lampen** in einer Maschine, egal mit welchen Nummern; mehr sind ein Fehler.
- **In der Frame-Liste der virtuellen Maschine** hat eine solche Lampe eine andere, freie Nummer:
  die, die sie auf dem Bus hat.

## Dateien: Standard und je Variante

Die Dateien, mit denen eine Maschine spielt, die git aber nie aufnimmt, werden auf eine Weise
gewählt, jede in einem eigenen Kasten auf der Seite der Maschine und auf der Seite jeder Variante:

- **VPX-Tisch:** der Tisch, auch das, was `Aus VPX-Tisch` und `Unterseite zeichnen` auf der
  Spielfeld-Seite ohne Nachfrage nehmen (in ihrem Menü: `Anderen Tisch wählen …`).
- **Backglass (directB2S):** der B2S-Backglass.
- **PUP-Paket** und **AltSound-Paket:** der Ordner eines Pakets.
- **ROM:** das Zip des ROMs.

**An der Maschine** ist jeder Kasten der Standard aller Varianten.

- **Kopie oder Verweis:** `Wählen …` fragt nach. `Ins Projekt kopieren` legt eine Kopie in den
  Tisch-Ordner des Projekts (`tables/vpx-tables/`, neben einer Projektdatei `<Name>
  tables/vpx-tables/`): Sie reist mit dem Projektordner und kommt, wie alles in `tables/`, nie
  in git. `Dort verweisen, wo er liegt` merkt sich nur den Pfad. Ein Verweis lässt sich später
  mit `Ins Projekt kopieren` hereinholen. Ein noch nicht gespeichertes Projekt kann nur
  verweisen.
- **Der Pfad:** relativ zum Projektordner, wenn die Datei darin liegt, sonst absolut.
- **Speichern unter:** Die Kopien des Projekts gehen mit an den neuen Ort. Außerhalb des Projekts
  verwiesene Dateien lassen sich dort als Kopien einbetten (`Kopien einbetten`) oder bleiben
  Verweise (`Verweise behalten`).

**An einer Variante** hat jeder Kasten drei Zustände:

- **Erben** (nichts gewählt): Der Kasten sagt, womit die Variante spielt.
- **Ein eigenes:** hier gewählt, wie an der Maschine. `Erben` nimmt es wieder heraus.
- **Deaktiviert:** `Deaktivieren`: keins für diese Variante, was die Maschine auch hat. Trinity
  hat kein ROM; eine Variante kann ohne das PUP-Paket der Maschine spielen.

**Womit eine Variante spielt**, das erste von:

1. ihrem eigenen Kasten (`Deaktiviert` geht vor allem);
2. ihren eigenen Dateien dieser Art: eine `.vpx` oder `.directb2s` neben ihrem Tisch in ihrem
   Tisch-Ordner, ein Paket oder ROM, das auf ihrer Seite `Medien` importiert ist (darauf
   arbeiten die Paket-Editoren);
3. dem Kasten der Maschine;
4. den eigenen Dateien der Maschine dieser Art.

Ein eigenes Spiel (Engine `script`) hat kein ROM, außer sein Kasten nennt eines.

**Wohin es kommt**, wenn das Projekt gespeichert, ein Tisch gespielt oder exportiert, der
Spielordner oder Tisch-Ordner der Variante geschrieben wird:

- der Tisch oben in seinen Tisch-Ordner, der Backglass daneben unter dem Namen des Tisches (so
  finden ihn Visual Pinball X und sein B2S-Plugin, das ppuc lädt);
- das ROM als `pinmame/roms/<ROM>.zip`, unter dem Namen des ROMs, wie die Datei auch heißt. Der
  ROM-Kasten warnt, wenn die Namen abweichen, und bei einer ROM-Variante ohne ROM;
- das AltSound-Paket unter `pinmame/altsound/<ROM>/`, das PUP-Paket unter `pup/pupvideos/<ROM>/`
  (im Tisch-Ordner `pupvideos/<ROM>/`);
- `B2S`, `PUP` und `AltSound` in der `ppuc.ini` folgen aus dem, was da ist.

Das sind die Orte, die die eigenen Dateien einer Variante schon immer hatten: ppuc und libppuc
lesen denselben Spielordner wie bisher.

## Anzeigen, Betrieb


Die Einstellungen, die ppuc-pinmame aus der `ppuc.ini` des Spielordners liest, stehen auf Seiten
nach Aufgaben, nicht in einem Formular je Datei. Die der Maschine:

- `Anzeigen`: was an der Maschine angeschlossen ist. Mit `Alle Einstellungen zeigen`
  `Abgerundete DMD-Ecken` und `Anzeige streamen (Remote Backbox)`, die Adresse, an der eine
  entfernte Backbox die Anzeige empfängt; darunter im Baum jedes Display als eigene Seite: jedes DMD (ZeDMD über USB, WLAN oder
  SPI, Pixelcade, PIN2DMD, PinDMD3) und der `Backbox-Bildschirm`, das LCD in der Backbox (welcher
  Bildschirm, seine Größe). Eine Maschine kann mehrere DMDs haben, von verschiedenen Herstellern.
  `Angeschlossen` oben auf der Seite eines DMDs sagt, ob die Maschine es hat (sein `Enabled`); ein
  nicht angeschlossenes ist im Baum grau und bleibt dort erreichbar, um es einzuschalten. Nicht
  gesetzt, gilt ppucs Standard: Ein ZeDMD über USB ist angeschlossen, die anderen nicht.
  `Monitore`, als Erstes unter `Anzeigen`, listet die Monitore der Maschine nach der
  Bildschirmnummer, die ppuc ihnen gibt, mit Namen und Größe: meist der große Backbox-Monitor mit
  dem Translite, einem B2S-Backglass oder einem PUP-Pack, und oft ein zweiter für ein virtuelles
  DMD. Der Backbox-Bildschirm und das virtuelle DMD jedes Spiels wählen ihren Bildschirm dann nach
  Namen daraus; weitere Monitore spricht ein PUP-Pack selbst an. `PUP-Fenster` sagt, welches
  Fenster eines PUP-Packs ein Monitor zeigt (Backglass, Score-Ansicht (FullDMD), Topper): `Auf
  USB-Stick exportieren...` wandelt die PUP-Packs dafür um ([Medien](10-media.md), Ein PUP-Pack
  für eine Maschine umwandeln). Die Liste wird nicht in den Spielordner geschrieben. Welche
  davon ein Spiel nutzt und ob es ein virtuelles DMD oder sein Scoreboard auf dem
  Backbox-Bildschirm zeigt, entscheidet das Spiel ([Spiele](07-games.md), Anzeigen).
- `Betrieb`: die serielle Leitung, das Timing der Boards, die Ballsuche, die Münztür, das NVRAM,
  Firmware-Updates, die Service-Werkzeuge, die Abtastrate der Soundkarte.

Die eines Spiels stehen bei seiner Variante ([Spiele](07-games.md)):

- `Pakete und Regeln`: die Packs des ROMs, die Einfärbung, die Regeln, das NVRAM.
- `Anzeigen`: welche Anzeigen der Maschine das Spiel nutzt.
- `Ton`: die Lautstärken, die Pause zwischen Songs, die Sprachausgabe.
- `Attract-Modus`: die Folien auf dem Backbox-Bildschirm.
- `Startmenü-Karte`.

 Jede Einstellung der `ppuc.ini`
steht auf einer dieser Seiten; eine Seite der Datei, wie sie ist, gibt es nicht. Eine leer gelassene Einstellung wird nicht geschrieben, und ppuc nimmt seinen eigenen
Standardwert; der graue Text ist der Wert, den die Referenzdatei von ppuc als Beispiel angibt, und
das ist oft der Standardwert. Fahr mit der Maus über eine Einstellung, um zu sehen, was sie
bewirkt.

## Gemeinsame Dateien

`Gemeinsame Dateien` enthält die Dateien der Maschine, die jede Variante in ihren Spielordner
übernimmt: oft das Spielfeldbild, in einem älteren Projekt auch die Translites und die Musik. Eine
Variante lässt eine gemeinsame Datei auf ihrer eigenen Seite `Medien` weg oder setzt eine eigene
Datei mit demselben Namen an ihre Stelle ([Medien](10-media.md)).

## Handbuch und Quellen

`Handbuch und Quellen`, die letzte Seite der Maschine, bewahrt, was über das Originalspiel bekannt
ist, für alle, die daran arbeiten. Das Reverse Engineering eines ROMs und das Schreiben von Regeln
für ein Spiel stützen sich darauf: Die Schalter-, Lampen- und Spulentabellen des Handbuchs sind
der Ausgangspunkt der Verkabelung, seine Einstellungen und Regelseiten sagen, was das ROM tun
soll, und die Regelblätter und Strategieführer von Spielern sagen, was es im Spiel tut, oft mit
Werten, die das Handbuch auslässt. Nichts von der Seite kommt in den Spielordner.

- `Originalhandbuch`: das Handbuch der Originalmaschine, das Betriebs-, Service- oder
  Ersatzteilhandbuch oder die Schaltpläne. `Handbuch-Datei hinzufügen …` nimmt einen Scan (PDF
  oder Bilder) ins Projekt, `Link hinzufügen` legt eine Zeile für seinen Ort im Web an; eine Zeile
  kann beides haben. `Lokale Datei verknüpfen …` verknüpft stattdessen einen Scan auf diesem
  Computer, der zu groß ist oder nicht weitergegeben werden darf: Er bleibt, wo er ist, kommt
  nicht ins Projekt und öffnet sich nur auf einem Computer, der ihn dort hat. Solange keins da
  ist, fragt der erste Schritt der Übersicht danach.
- `Regelblätter, Tipps und Spieltaktiken`: was das Spiel tut und wie man es spielt: Regelblätter,
  Strategieführer, Tipps von Spielern, Cheat Sheets, Easter Eggs. Jede Quelle ist ein Link, ein
  Dokument des Projekts oder beides, von der Art `Regelblatt`, `Tipps und Taktik` oder `Anderes`.
- `Weitere Dokumente`: die anderen Dateien des Projekts, das Autorenhandbuch, Namenslisten,
  Notizen.

Jedes Handbuch und jede Quelle hat ein `Kürzel`, mit dem man sie zitiert, `M1` für ein Handbuch
und `R1` für ein Regelblatt, so wie sie hinzukommen, damit die Notizen einer Regel oder das
Autorenhandbuch sagen können, woher ein Wert stammt („R2: 10M am rechten Orbit“). Schreib unter
`Notiz`, wie weit man ihr trauen kann und auf welchem Stand sie ist: Ein Regelblatt, das älter als
das ROM ist, beschreibt vielleicht Werte, die das ROM geändert hat, und Quellen widersprechen sich.
Ein Doppelklick auf die Datei einer Zeile oder `Öffnen` zeigt sie; ein Link öffnet sich im
Browser, ein Link auf eine Datei dieses Computers (`file:` oder ein als Link eingetippter Pfad wie
`/…` oder `~/…`) im Betrachter des Systems. `Entfernen` nimmt eine Zeile heraus, und ihre Datei mit, außer eine andere Zeile nennt
sie. Die Bibliothek zeigt die Dateien als das Originalhandbuch oder die Quelle, die sie sind.

## Handbücher

Ein Projekt hat zwei Arten von Handbuch, beide Markdown-Dateien. Das **Autorenhandbuch**, eine
`.md` unter `Weitere Dokumente`, sagt, wie das Spiel gemacht ist: die Namen, woher jede Regel
stammt, wie man es startet und testet; es wird nicht exportiert. Das **Spielerhandbuch** einer
Variante ist `HANDBOOK.md` unter den eigenen Dateien der Variante (ihre Seite `Medien`) und sagt,
wie ihr Spiel gespielt wird; es kommt in den Spielordner der Variante. Der Kasten `Handbücher` auf
der Seite `Maschine` zeigt das Autorenhandbuch und das Spielerhandbuch jeder Variante, die Seite
einer Variante ihr Spielerhandbuch; `Öffnen` zeigt eines in einem Fenster neben dem Editor, und
`Im Standardprogramm öffnen` gibt es dort an den Betrachter des Systems. Bilder, die das Markdown
mit einem Pfad neben ihm nennt (`![Lampen](handbook/lamps.jpg)`), zeigt das Fenster.
`Als PDF exportieren …` schreibt das Handbuch als A4-PDF, für den Druck gesetzt: Ein Bild vor der ersten Überschrift ist das Titelbild, allein auf
der ersten Seite; ein Kapitel
(`##`) beginnt auf einer neuen Seite; ein Bild, das höher als breit ist (eine Karte neben dem
Text), steht rechts am Anfang seines Abschnitts, der Text fließt darum, und dieser Abschnitt
beginnt auf einer neuen Seite; andere Bilder stehen mittig, höchstens etwa halb so breit; eine
Tabelle, die über einen Seitenumbruch liefe, beginnt auf der nächsten Seite. Links auf eine Überschrift (`[Ranks](#3-ranks)`, der Anker wie
GitHub ihn bildet) springen im PDF dorthin. Wo
es noch keines gibt,
sagt der Kasten, wo es hingehört. Die Bibliothek nennt beide.

## Einstellungen in Stufen

Eine Seite zeigt, was ein Spiel braucht und was ändert, wie es sich spielt; die fett gesetzten
Einstellungen braucht ein Spiel (das ROM, die Engine, seine Packs, das DMD). `Alle Einstellungen
zeigen` nimmt die Experteneinstellungen dazu: Pfade, die sich aus dem Spielordner ergeben, Zeiten,
Firmware-Updates, Details der Darstellung. Das Kästchen sagt, wie viele ausgeblendet sind, und das
Tool merkt sich die Wahl. Eine Einstellung mit einem Wert wird immer gezeigt, außer der Wert ist ppucs eigener Standardwert:
Ein aus config-tool importiertes Spiel hat jeden Schlüssel mit seinem Standardwert geschrieben, und
die zählen als nicht gesetzt.

## Diagnosen für einen Lauf

Diagnosen gehören nicht zu einem Projekt: die Debug-Ausgaben, die Testmodi, `NoSound`,
`SwitchMonitor` und Ähnliches wählst du für einen Lauf im Dialog `Mit ppuc-pinmame spielen` ([Projektdateien](02-project-files.md), Aus dem Tool spielen). Setzt ein Projekt trotzdem eine, etwa ein importiertes Spiel, steht sie unter `Nur
für einen Lauf`, um sie zu löschen, und die Prüfungen warnen: Gespeichert wirkt sie bei jedem Start
der Maschine.

## Nur das PPUC-Paket

Ein Spiel ist ein PPUC-Paket: ein Tischordner mit dem Spiel in `ppuc/<spiel>/`, dessen Ordner
sagen, wo seine Dateien liegen (`io-boards.yaml`, `pinmame/`, `rules/`, `music/`, `translite-on.*`,
`pup/`). Ältere Layouts werden nicht unterstützt, und die Pfad-Einstellungen, die sie brauchten,
werden nicht angeboten: `[Paths]` ConfigFile, Rom, Serial, PinmamePath, Rules, MusicFiles,
Translite, TransliteAttract und `[Runtime]` AltSoundFolder, PUPFolder. Ein Spiel, das sie hat,
verliert sie beim Öffnen oder Importieren, und das Tool sagt es: `[Paths] Rom` wird zu `[Game]
Rom` und `[Paths] Serial` zum seriellen Port der Maschine, wo diese nicht gesetzt sind; die
anderen entfallen. Speichere das Projekt danach.

## Aus config-tool

Ein aus config-tool importiertes Spiel hat jede Einstellung geschrieben, mit den Standardwerten
von config-tool, weil config-tool sie alle geschrieben hat. Einstellungen in der Datei, die die
Referenz von ppuc nicht kennt, stehen am Ende von `Betrieb` (die der Maschine) oder `Pakete und
Regeln` (die einer Variante), unter `Nicht in ppucs Referenz`.
