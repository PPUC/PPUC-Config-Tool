# Regeln

Eine Regel ist Lua, das `ppuc-pinmame` aus `rules/` im Spielordner lädt, in der Reihenfolge ihres
Feldes `Reihenfolge`. Alle Regeln eines Spiels laufen in einem Lua-State: Was eine Regel auf die
Tabelle `ppuc` legt, können die anderen aufrufen. Eine deaktivierte Regel oder eine ohne Lua wird
nicht in den Spielordner geschrieben.

Wähle eine Regel im Baum: Die Seite ist ihr Lua, in voller Höhe. Die Felder der Regel (Titel,
Reihenfolge, Art, Varianten, Beschreibung) stehen in einer Seitenleiste rechts. `Details` darüber
schließt und öffnet sie; geschlossen fasst die Leiste die Regel stattdessen zusammen
("Reihenfolge 600 · Spielregel · Trinity"). Ziehe ihren Rand, um sie breiter zu machen. Das Tool
merkt sich beides, für jede Regel und den nächsten Start.

## Zusatzeffekte und Spielregeln

Regeln stehen unter den Varianten, in denen sie laufen ([Spiele](07-games.md)),
in zwei Gruppen:

- **Zusatzeffekte** laufen neben dem Spiel, dem des Original-ROMs oder eines Custom Games:
  LED-Shows, GI-Farben, PUP- und Serum-Trigger, Sprache, der Interceptor. Jede Variante hat sie.
- **Spielregeln** gehören einem Custom Game: Punkte, Modi, Bonus, Attract. Nur ein Custom Game hat
  sie, und sie laufen nur, wo die Script-Engine läuft.

`Art` sagt, was eine Regel ist, `Varianten`, in welchen Varianten sie gilt; keine angekreuzt heißt
alle, und eine solche Regel steht unter jeder Variante. `Regel hinzufügen` im Menü der Gruppe einer
Variante fügt dieser Variante eine Regel dieser Art hinzu. Eine Spielregel ohne Custom Game, in dem
sie laufen kann, steht oben unter `Regeln`. Regeln von vor den Varianten bekommen ihre Art beim
Öffnen: die eines Custom Games sind Spielregeln, die eines ROM-Spiels Zusatzeffekte.

## Lua schreiben

- **Farben** markieren Luas Schlüsselwörter, Strings, Kommentare, Zahlen und ppucs eigene
  Funktionen und Handler. Eine Funktion auf der Tabelle `ppuc`, die nicht von ppuc ist, bleibt
  ohne Farbe.
- **Vervollständigung** öffnet sich, während du einen Namen mit drei oder mehr Buchstaben tippst,
  oder `ppuc.`, und mit Ctrl+Space jederzeit. Sie bietet an
  - ppucs Funktionen, mit dem, was sie erwarten: `ppuc.pulseCoil(number, durationMs)`;
  - ppucs Handler, eingefügt als Gerüst: `function ppuc.onSwitchChanged(number, state)`
    und sein `end`;
  - Luas Schlüsselwörter und die Teile von Lua, die ppuc öffnet (`string`, `table`, `math`,
    `pairs`, ...);
  - die Schalter, Spulen, Lampen und LEDs des Spiels nach Namen: Tippe `sling` und wähle
    `switch 12  Left Slingshot`, und `12` wird eingefügt.
- **Handler hinzufügen** fügt das Gerüst eines Handlers am Ende der Regel ein, oder springt zu ihm,
  wenn die Regel ihn schon hat.
- Die Zeile **unter dem Text** sagt, was die Funktion am Cursor erwartet und tut, und was die
  Prüfungen in der Zeile des Cursors gefunden haben.
- Return behält die Einrückung bei und rückt nach `then`, `do`, `else`, `repeat` und den
  Parametern einer Funktion ein; Tab fügt zwei Leerzeichen ein.

### lua-language-server

Ist [lua-language-server](https://luals.github.io) installiert (`brew install
lua-language-server` unter macOS), weiß der Editor mehr über das Lua als seine eigenen Prüfungen:

- **Warnungen** des Servers werden am Rand neben denen der Prüfungen markiert, und die Zeile
  unter dem Text nennt sie: ein Name, der nirgends definiert ist, eine unbenutzte Variable, ein
  Aufruf mit zu wenigen Argumenten.
- **Hover** über einem Namen: Der Tooltip sagt, was er ist, seine Parameter und seine
  Beschreibung.
- **F12** oder Strg+Klick (Cmd+Klick unter macOS) springt dorthin, wo der Name unter dem Cursor
  definiert ist, auch in einer anderen Regel: Diese öffnet sich an der Zeile. Ist der Name in
  ppucs API oder im Spiel-Kit definiert, die nicht zum Projekt gehören, nennt ein Hinweis die
  Datei und die Zeile.

Der Server sieht alle Regeln der Variante, in der die gezeigte Regel läuft, so wie ppuc sie in
einen Lua-State lädt, eine Definitionsdatei der API von ppuc und bei einem Custom Game auf PPUCs
Game-Kit (`kit: true`) das Kit neben dem `ppuc-pinmame` aus Einstellungen -> Ausführen. Das Tool
legt diese Dateien in seinem eigenen Datenordner ab; das Projekt bleibt unverändert.
`Einstellungen -> Ausführen -> lua-language-server` nennt das Programm, wenn es nicht im PATH
liegt oder von Homebrew kommt. Ohne Server arbeitet der Editor wie bisher.

`ppuc.game.*` und `ppuc.dmd.*` gibt es nur unter `engine: script` (ein Spiel ohne ROM). Eine Regel,
die auch ein ROM-Spiel nutzt, prüft auf sie: `if ppuc.game then ... end`.

## Prüfungen

Jede Änderung wird sofort geprüft, mit dem Lua, das ppuc ausführt (5.5). Die Markierungen vor den
Zeilennummern und das Feld Meldungen zeigen

- **Fehler**: Lua, das sich nicht kompilieren lässt, in seiner Zeile. ppuc würde das Laden der
  Regel ablehnen.
- **Warnungen**:
  - den Aufruf einer Funktion, die ppuc nicht hat (`ppuc.pulseColi`), es sei denn, eine andere
    Regel des Spiels definiert sie;
  - einen Handler, den ppuc nie aufruft (`function ppuc.onSwichChanged`);
  - eine Schalter-, Spulen- oder Lampennummer, als Zahl geschrieben, die das Spiel nicht hat:
    `ppuc.pulseCoil(98, 20)`, wenn kein Ausgang Spule 98 ist. Geprüft für `switchState`,
    `suppressSwitch`, `sendSwitchToCpu`, `isButtonSwitch`, `excludeFromSwitchReport`,
    `pulseCoil`, `setCoil`, `ppuc.game.fastFlip`, `blinkLamp`, `stopBlinkLamp` und
    `setLampColor`. Eine Nummer in einer Variablen wird nicht geprüft.

Doppelklick auf eine Meldung springt zu ihrer Zeile. Die Regel wird nicht ausgeführt: Was sie an
der Maschine tut, probierst du weiterhin an der Maschine aus, oder mit `ppuc-pinmame --bench-play`.

`ppuc-config info <game>` gibt dieselben Prüfungen aus.

## Regeln auf dem Spielfeld

`Ausführen -> Regeln auf dem Spielfeld...` zeigt, was die Regeln eines Custom Games tun, ohne
Maschine und ohne Tisch.

- **Links** stehen die Modes der Variante in ihren Gruppen und ihre Shots.
- **In der Mitte** ist das Spielfeld. Wähle einen Mode, und er startet im Simulator von ppuc:
  - die Lampen, die er einschaltet, in ihren Farben und blinkend wie an der Maschine;
  - in Blau die Schalter der Shots, auf die er wartet;
  - kleiner die Lampen, die andere Regeln währenddessen einschalten (`Nur die Lampen dieses Modes`
    blendet sie aus).
- **Rechts** stehen die Texte des Modes, seine Shots und Werte und sein Lua. `Regel bearbeiten`
  öffnet die Regel im Hauptfenster.

Das Fenster folgt dem Projekt: Lass es neben dem Regeleditor offen, und ein Mode startet kurz nach
deiner Änderung neu. `Neu starten` tut das von Hand, `Pause` hält die Zeit an. Was Lua an den
Regeln beanstandet, steht unten; ein Doppelklick öffnet die Regel.

Was es braucht:

- **Eine Variante mit Lua-Regeln** (`engine: script`). Die Lampen eines ROM-Spiels steuert das ROM.
- **PPUCs Game-Kit** vom `ppuc-pinmame` aus Einstellungen -> Ausführen. Ohne das Kit gibt es keine
  Liste der Modes, nur den Attract Mode und den Beginn eines Spiels.
- **Plätze auf dem Spielfeld** für Schalter und Lampen und ein Bild: siehe
  [Spielfeld](06-playfield.md).

Manche Modes starten nicht zu Beginn eines Spiels, weil sie etwas brauchen, das das Spiel erst
erreichen muss. Für sie zeigt das Fenster die Shots, auf die sie warten.

Hier rollt keine Kugel, und die Shots eines Modes lassen sich nicht treffen. Zum Spielen der Regeln
nimm `Ausführen -> In Visual Pinball X spielen...` mit dem PPUC-Plugin. GI-Strings werden nicht
gezeichnet.

## Regeln aus Blöcken (Blockly)

Eine Regel, die aus Blöcken gebaut ist (Blockly, wie in config-tool), behält ihre Blöcke im
Projekt, und ihr Lua ist das, was die Blöcke ergeben. Ihre Seite hat zwei Reiter: `Blöcke`, den
Blockeditor mit den Blöcken und der Werkzeugleiste von config-tool, und `Lua`, das Lua, das sie
ergeben, nur zum Lesen. Eine neue Regel aus Blöcken entsteht mit `Regel aus Blöcken hinzufügen`
im Menü der Regeln im Baum, oder mit `Aus Blöcken bauen` auf der Seite einer Lua-Regel, deren Lua
noch leer ist. Jede Änderung der Blöcke erzeugt das Lua neu und ist ein Schritt zum
Rückgängigmachen; Änderungen, die innerhalb von anderthalb Sekunden aufeinander folgen, sind ein
Schritt.

Auf macOS ist der Blockeditor im Fenster (Qt WebView, mit dem WebKit des Systems). Auf Windows und
Linux öffnet `Blöcke im Browser bearbeiten` ihn in deinem Webbrowser: Das Tool stellt die Seite
nur auf deinem Rechner bereit (127.0.0.1, unter einem eigenen Schlüssel) und übernimmt jede
Änderung sofort, und ein Rückgängig im Tool erreicht die Seite. Lass das Tool offen, während du
bearbeitest; zeigt es eine andere Regel oder ist die Regel nicht mehr aus Blöcken gebaut, sagt die
Seite das, und ihre Änderungen werden nicht übernommen. Die Umgebungsvariable
`PPUC_CONFIG_BLOCKS_IN_BROWSER=1` nimmt auch auf macOS den Browser.

Das Tool prüft auch das Lua: Ein seitdem geändertes Lua (von Hand, per Skript) ist eine Warnung
unter Meldungen, und die Seite der Regel bietet `Lua aus den Blöcken` (die Änderung geht
verloren, ebenso bei der nächsten Änderung der Blöcke) oder `Zur Lua-Regel machen` (die Blöcke
bleiben im Projekt, ergeben aber nichts mehr). Eine Lua-Regel, deren Blöcke noch da sind, bietet
`Zurück zu den Blöcken`.

`ppuc-config blockly <Projekt>` listet die Blockly-Regeln und ob ihr Lua das ihrer Blöcke ist; mit
`--write` erzeugt es das Lua der abweichenden neu aus ihren Blöcken und speichert.
