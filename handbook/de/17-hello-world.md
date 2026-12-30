# Hello World mit einem Board

Ein Board, ein Taster, eine LED: Du drückst den Taster, und die LED geht an. Dieses Kapitel geht
den ganzen Weg dorthin, vom leeren Projekt bis zur Regel in Lua.

- **Teil 1 braucht keine Hardware.** Das Board läuft im Board-Simulator.
- **Teil 2 ist dasselbe Projekt auf einem echten IO_16_8_1.**
- **Nirgends 48 V.** Alles hier läuft mit 5 V. Spulen kommen später.

## Was du brauchst

Für Teil 1:

- dieses Tool
- **ppuc** mit `ppuc-pinmame`, `ppuc-bus` und dem Board-Simulator `ppuc-io-sim`, die zusammen
  kommen. Wähle `ppuc-pinmame` in `Einstellungen...` unter `Ausführen`; die anderen werden
  daneben gefunden.

Für Teil 2 außerdem:

- ein **IO_16_8_1** und ein USB-C-Kabel, das Daten überträgt
- einen **USB-RS485-Adapter**, der 250000 Baud kann
- ein **5-V-Netzteil** mit 1 A oder mehr
- einen **Taster**, der beim Drücken schließt
- einen kurzen **WS2812-LED-String**, zum Beispiel mit acht LEDs
- etwas Kabel

## Teil 1: am Schreibtisch

### Das Projekt

1. `Datei -> Neues Projekt`, `Ein eigenes Spiel in Lua`.
2. Rechtsklick auf `Maschine`, `Board hinzufügen`. Es ist ein `IO_16_8_1` mit der Nummer 1. Nenne
   es `My first board`.
3. Rechtsklick auf das Board, `Schalter hinzufügen`. Nenne ihn `Button` und hake `Gehäusetaste`
   an. Er hat Nummer 1 und Anschluss 1.
4. Rechtsklick auf das Board, `LED-String hinzufügen`. Nenne ihn `LEDs` und setze `Anzahl LEDs`
   auf das, was dein String hat, hier 8. Sein Anschluss ist 25.
5. Rechtsklick auf den String, `LED hinzufügen`. Nenne sie `Hello` und wähle als `Farbe` ein
   Grün. Sie hat Nummer 1 und ist die erste LED des Strings.

Die Namen sind frei wählbar; hier heißen sie wie im fertigen Beispiel.

### Ohne das geht es bei einem Flipper nicht

ppuc spielt ein Spiel ohne ROM nur, wenn es eine Starttaste hat, einen Trough für die Bälle und
eine Spule, die einen Ball hinauskickt. Dein Board hat keinen Trough, also gib ihm einen, der
**nicht angeschlossen** ist:

1. Rechtsklick auf das Board, `Schalter hinzufügen`. Nenne ihn `Trough (not connected)`.
2. Rechtsklick auf das Board, `Ausgang hinzufügen`. Nenne ihn `Trough kicker (not connected)`.
3. Öffne unter `Varianten` das `Custom Game` und seine Seite `Spiel ohne ROM`:
   - `Start switch`: der Taster
   - `Trough: switches`: der Trough
   - `Trough: kick coil`: der Trough-Kicker

In diesem Trough liegt nie ein Ball, also beginnt kein Spiel, und die Spule wird nie ausgelöst. Es
spielt nur deine Regel.

### Die Regel

1. Unter dem Custom Game: Rechtsklick auf `Spielregeln`, `Regel hinzufügen`.
2. Öffne `Details` und setze den `Titel` auf `Hello World`.
3. Trage das hier als ihr Lua ein:

```lua
-- Hello World: the button switches the LED on and off.
local BUTTON = 1
local LED = 1

local on = false

function ppuc.onSwitchChanged(number, state)
  if number == BUTTON and state == 1 then
    on = not on
    ppuc.setLamp(LED, on)
    print(on and "Hello World!" or "Good bye!")
  end
end
```

Was da steht:

- `ppuc.onSwitchChanged` wird aufgerufen, sobald sich ein Schalter ändert; `state` ist 1, wenn er
  schließt.
- `BUTTON` und `LED` sind die **Nummern** der beiden im Projekt, nicht ihre Anschlüsse.
- `ppuc.setLamp` schaltet die LED. Ihre Farbe kommt aus dem Projekt.
- `print` schreibt ins Protokoll.

`Meldungen` muss jetzt leer sein. Speichere das Projekt.

### Ausprobieren

1. `Ausführen -> Virtuelle Maschine...`
2. Wähle den Modus `Lua-Spiel`, dann `Start`. Nach ein paar Sekunden ist das Board bereit.
3. Gehe zum Reiter `Verkabelung` und klicke mit gedrückter Alt-Taste auf den Taster (unter macOS
   die Wahltaste).

Die erste LED des Strings wird grün, und das Protokoll sagt `Hello World!`. Der nächste Klick
schaltet sie wieder aus.

Dort läuft die echte Firmware des Boards. Klappt es hier, stimmt das Projekt, und es fehlt nur
noch die Verkabelung. Mehr zu diesem Fenster: [Virtuelle Maschine](14-virtual-machine.md).

## Teil 2: auf dem echten Board

### 1. Die Firmware

Ein neues Board bekommt seine Firmware einmal über USB. Später wird sie über den Bus aktualisiert
([Boards](15-boards.md)).

1. Schließe nichts außer dem USB-Kabel an das Board an.
2. Halte `BOOT`, drücke kurz `RESET`, lass `BOOT` los. Das Board erscheint am Computer als
   USB-Laufwerk `RPI-RP2`.
3. Kopiere das Image für das Board darauf: `IO_16_8_1-<version>.uf2` aus dem Ordner `firmware`
   neben `ppuc-pinmame`. Nimm keines für einen anderen Board-Typ.
4. Das Laufwerk verschwindet, und das Board startet. Seine LED leuchtet, mit einer ganz kurzen
   Lücke jede Sekunde: Es läuft und wartet auf den Host.

Zieh das USB-Kabel ab.

### 2. Adresse und Jumper

- **DIP-Schalter ADDRESS:** Schalter 1 auf ON, 2 bis 4 auf OFF. Das ist Nummer 1, wie im Projekt.
- **JP2** schließen: Dieses Board ist das Ende des Busses.
- **JP1 und JP3** nur schließen, wenn dein Adapter keine Bias-Widerstände hat. Das steht in seinem
  Datenblatt.

### 3. Die Verkabelung

**Ohne Strom.** Die Namen sind die, die auf dem Board aufgedruckt sind.

| Von | Nach |
|---|---|
| Netzteil + 5 V | `5_IN` |
| Netzteil Masse | `G` daneben |
| LED-String 5 V | ein weiterer `5_IN` |
| LED-String Dateneingang (`DIN`) | `25` |
| LED-String Masse | `G` neben `25` |
| Taster, eine Seite | `1` |
| Taster, andere Seite | das äußerste `G`, am Ende der Reihe 13 bis 16 |
| Adapter `A` | `A` neben `SHD` |
| Adapter `B` | `B` neben `SHD` |
| Adapter Masse, falls er eine hat | das äußerste `G` derselben Klemme |

- **Nur 5 V.** Lass `HV_IN` und alles mit der Aufschrift `HV` frei. 5,5 V sind an `5_IN` die
  Grenze; mehr kann das Board zerstören.
- **Der LED-String hat eine Richtung.** Die Daten gehen bei `DIN` hinein; Pfeile auf dem String
  zeigen davon weg.
- **USB versorgt den LED-String nicht**, nur das Board. Der String braucht das Netzteil.
- **A und B** sind bei manchen Adaptern vertauscht. Falsch herum geht nichts kaputt, das Board
  antwortet nur nicht.
- **Ältere Boards** haben an der Bus-Klemme und an der Reihe 13 bis 16 einzelne falsche
  Aufdrucke. Die in der Tabelle genannten stimmen bei allen.

### 4. Antwortet es?

1. Schalte das Netzteil ein und stecke den Adapter an den Computer.
2. `Ausführen -> Boards...`, den Port des Adapters wählen, `Verbinden`.
3. Board 1 steht in der Liste, als `IO_16_8_1` mit seiner Firmware.

### 5. Der Prüfstand

`Prüfstand starten`, noch ohne Regel:

- drücke den Taster: Er wechselt auf geschlossen und zurück
- schalte die Lampe `Hello` ein: Die erste LED wird grün

Beides klappt? Dann stimmt die Verkabelung. `Prüfstand beenden`, und schließe das Fenster.

### 6. Hello World

1. `Ausführen -> Mit ppuc-pinmame spielen...`
2. `Auf den Boards, über einen USB-RS485-Adapter`, mit dem Port des Adapters.
3. Spielen, und den Taster drücken.

Die LED geht an, und das Fenster sagt `Hello World!`.

## Wenn es nicht klappt

| Was du siehst | Was du prüfst |
|---|---|
| Kein Laufwerk `RPI-RP2` | ein USB-Kabel, das nur lädt; `BOOT` bei `RESET` nicht gehalten |
| Der Port des Adapters fehlt | sein Treiber; unter Linux die Gruppe `dialout` für deinen Benutzer |
| Das Board antwortet nicht | Strom? A und B vertauscht? ADDRESS **vor** dem Einschalten gesetzt? |
| Das Board antwortet nur manchmal | die Jumper: JP2, bei einem Adapter ohne Bias auch JP1, JP3 |
| Der Taster tut nichts | Anschluss 1 und Masse; probiere ihn zuerst am Prüfstand |
| Die LED bleibt dunkel | 5 V am String, `DIN` und nicht `DOUT`, eine gemeinsame Masse |
| Rot statt Grün | ein anderer `LED-Typ` des Strings: `RGB` statt `GRB` |
| Am Prüfstand geht es, im Spiel nicht | die Regel: ihre Nummern; einen Fehler nennt das Protokoll |

## Wie es weitergeht

- **Ändere die Regel.** `ppuc.blinkLamp(LED, 250, 250)` lässt die LED blinken,
  `ppuc.setLampColor(LED, "FF0000")` macht sie rot ([Regeln](08-rules.md)).
- **Gib dem String einen Effekt**, einen Kometen oder einen Regenbogen ([Effekte](09-effects.md)).
- **Ein zweites Board:** eine eigene Adresse, der Bus vom ersten Board zum zweiten, und JP2 nur
  auf dem letzten geschlossen ([Verkabelung](05-wiring.md)).
- **Die erste Spule** braucht 48 V, und das ist eine andere Sache:
  - Lies zuerst [Verkabelung](05-wiring.md): zwei eigene Kabel für jede Spule, nie gebrückt.
  - Setze ihren `Maximaler Puls (ms)`, bevor du sie anschließt. Er bewahrt die Spule vor dem
    Durchbrennen.
  - Probiere sie am Prüfstand aus, der eine Spule immer nur kurz pulst.
  - Schalte die 48 V aus, bevor du an die Verkabelung gehst. Der große Kondensator auf dem Board
    bleibt noch eine Weile geladen: Miss nach, bevor du hineingreifst.

Das fertige Projekt liegt im Repository dieses Tools, `examples/hello-world`:
`Datei -> Spielordner importieren...` öffnet es.
