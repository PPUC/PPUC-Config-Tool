# Virtuelle Maschine

`Ausführen -> Virtuelle Maschine...` lässt die Maschine ohne Kabinett laufen. Ihre Boards laufen
im Board-Simulator von io-boards mit ihrer echten Firmware, und ppuc-pinmame spielt darauf wie in
der Maschine.

Du siehst, was passiert, und kannst Schalter drücken, bevor irgendetwas verkabelt ist.

## Was sie braucht

- **ppuc-pinmame**, wie für `Ausführen -> Mit ppuc-pinmame spielen...` (Einstellungen, unter
  Ausführen).
- **Den Board-Simulator**, `ppuc-io-sim`. Er wird neben ppuc-pinmame gefunden, in dessen Ordner
  `sim/` oder im PATH. ppucs `build.sh` baut ihn, die `sim/build.sh` von io-boards auch.
- **Eine libppuc mit dem Transport des Simulators** in ppuc-pinmame (libppuc 538bfdf oder
  neuer). Ohne sie zeigt das Protokoll laufende Boards, aber ppuc-pinmame erreicht den Bus nie.
- **Für den Prüfstand ppuc-bus**, das mit ppuc neben ppuc-pinmame kommt. Der Prüfstand braucht
  kein ppuc-pinmame.

## Einen Lauf starten

1. Den **Modus** wählen:
   - **Prüfstand**: die Boards der Maschine auf ppuc-bus, wie mit `Ausführen -> Boards...` am
     Kabinett ([Boards](15-boards.md)). **Von Hand**, der **Spulentest** (jede Spule der Reihe
     nach, einmal pro Sekunde) oder der **Lampentest** (jede Lampe der Reihe nach).
   - **Lua-Spiel**: eines der eigenen Spiele des Projekts.
   - **Original-ROM**: eine Variante, die das ROM spielt.
2. Die Variante wählen, beim Prüfstand auch den Test.
3. `Start`. Die Variante wird in ihren Laufordner geschrieben, der Simulator startet seine
   Boards, und ppuc-pinmame, beim Prüfstand ppuc-bus, konfiguriert sie.

**Am Prüfstand** treibt ein Klick auch die Ausgänge:

- ein Klick auf eine **Spule** pulst sie, für ihre maximale Pulszeit, höchstens 100 ms;
- ein Klick auf eine **Lampe** schaltet sie an oder aus, eine LED, die drei Lampen mischt, mit
  allen dreien;
- Schalter werden gedrückt wie in jedem Modus.

Es gelten dieselben Grenzen wie am Kabinett, weil dasselbe Programm sie setzt: immer nur eine
Spule, eine halbe Sekunde zwischen zwei Pulsen einer Spule. Stopp schaltet alle Ausgänge aus.

**Das Konfigurieren dauert.** Bevor ein Prüfstandtest weiterschaltet, schickt ppuc-bus den
Boards jede Einstellung einzeln, jede bestätigt: für eine ganze Maschine über tausend, etwa 13
Sekunden. Die Statuszeile zählt die bestätigten Einstellungen. Ein Stopp vor dem Ende lässt die
Boards halb konfiguriert, und ppuc-bus meldet dann Boards, die nicht bestätigt haben; das Log
sagt, dass das vom Stopp kommt. Scheitert die Konfiguration von selbst, ist es ein Befund.

**Pause** hält das Weiterschalten des Spulen- oder Lampentests an; die Statuszeile sagt es, mit
der Lampe, die sie hält. Der Lauf und seine
Aufzeichnung gehen weiter; `Weiter` schaltet wieder weiter.

**Stopp behält die Aufzeichnung.** Nach einem Lauf scrollst du in der Zeitleiste durch ihn und
holst die Ansichten zu jedem Moment davon zurück. Der nächste `Start` beginnt eine neue.

Für die eigenen Schalter-, Flasher- und LED-Strang-Tests von ppuc-pinmame
`Ausführen -> Mit ppuc-pinmame spielen...` nehmen.

Ein ROM braucht etwa 20 Sekunden zum Booten, bevor sich seine Lampen bewegen.

**Die Variante ist die gezeigte Maschine.** Alle drei Tabs folgen der gewählten Variante:

- ihr eigenes Spielfeldbild, sonst das der Maschine
- ihre Geräte und deren Nummern
- ihre Verkabelung

Während eines Laufs lässt sich die Variante nicht wechseln: erst den Lauf beenden.

Die Münztür schließt das Tool, sobald ein Board ihren Schalter bedient, wie in einem Kabinett:
Der Hochvolt-Zweig der Boards braucht sie, auch ein Spulentest. Geöffnet wird sie, indem du den
Schalter auswählst und `Halten` klickst.

`Stopp` beendet den Lauf. Das Schließen des Fensters beendet ihn auch.

## Drei Ansichten eines Laufs

Die Reiter zeigen denselben Lauf. Was du in einem auswählst, ist in den anderen ausgewählt, und
die Leiste rechts sagt, was es ist, wo es verkabelt ist und was es gerade tut.

- **Spielfeld**: das Spielfeldbild mit jedem platzierten Schalter, jeder Spule, Lampe und LED.
  - Ein geschlossener Schalter ist blau, eine feuernde Spule orange, eine leuchtende Lampe
    bernsteinfarben, eine LED in ihrer Farbe.
  - Ein Klick auf einen Schalter drückt ihn, etwa so lange, wie eine Kugel darüber rollt.
  - Umschalt-Klick oder das Kontextmenü hält ihn geschlossen, bis du wieder klickst.
- **Verkabelung**: der Verkabelungsplan, darüber gezeichnet, was gerade aktiv ist, Draht für
  Draht.
  - **Live wie auf dem Spielfeld**: ein geschlossener Schalter blau, eine eingeschaltete Spule
    orange, ihr Pin und ihre Drähte mit.
  - **LEDs in ihrer eigenen Farbe**: Jedes Kästchen der Kette eines LED-Strangs leuchtet in der
    Farbe und Helligkeit, die das Board ausgibt. Die Datenleitung des Strangs an seinem Board
    leuchtet, solange eine seiner LEDs an ist.
  - **Was sich ändert, blitzt auf**: kurz ein Ring darum, damit ein kurzer Spulenpuls im
    Spulentest oder die nächste Lampe des Lampentests zu sehen ist.
  - Ein Klick wählt aus. Alt-Klick drückt einen Schalter, Alt-Umschalt-Klick hält ihn.
- **Zeitleiste**: jedes Signal des Laufs über die Zeit, wie ein Logikanalysator es zeigt.

## Die Zeitleiste

**Eine Spur je Signal.** Jeder Schalter, jede Spule, jeder Motor, jede Lampe, jeder Flasher, jedes
GI und jede LED der Variante hat eine Spur, gruppiert unter ihrem Board. Ein Signal, das das
Projekt nicht kennt, bekommt eine Spur, sobald es etwas tut.

- Ein Schalter ist oben, solange er geschlossen ist.
- Aus ist eine dünne Grundlinie. An ist ein erhöhter Balken.
- Ein Ausgang ist so hoch wie seine Leistung: voll beim Puls einer Spule, niedriger beim Halten.
- Eine LED ist in ihrer Farbe gezeichnet; heller ist höher.
- Die erste Spur, **Boards und Bus**, markiert Boards, die starten und anhalten, ppuc-pinmame,
  das an den Bus kommt, und Befunde.
- Ein Klick auf den Namen eines Boards klappt seine Spuren ein. Eingeklappt markiert es weiter,
  wo sich eine davon änderte.
- **Eingeklappt bleibt eingeklappt.** Ein neuer Lauf, eine andere Variante und das nächste
  Fenster auf dem Projekt behalten eingeklappte Gruppen und ausgeblendete Arten, wie du sie
  verlassen hast.
- `Schalter`, `Lampen` und `Spulen` zeigen oder verbergen jede Spur dieser Art, in jedem Board,
  solange das Fenster offen ist. `Lampen` sind Lampen, Flasher, GI und LEDs; `Spulen` sind
  Spulen, Motoren und die anderen Ausgänge.

**Der Bus.** Die Gruppe `Bus` hat eine Spur je Sender auf der Leitung: den Host, dann jedes
Board.

- Jeder Frame ist ein Balken über seiner Zeit auf der Leitung, wie der RS485-Decoder eines
  Logikanalysators ihn zeichnet.
- **Farben**: Ausgabe-Frames orange, Schalter-Antworten blau, „keine Änderung“ grau,
  Konfiguration violett, Verwaltung petrol.
- **Rot**: eine Kollision (zwei Sender gleichzeitig) oder ein Frame mit falscher CRC.
- Herangezoomt sagt ein Balken seinen Typ und was er trägt.
- Ein Klick auf einen Frame zeigt ihn in der Leiste: Sender, Zeit, Länge, CRC, seinen Kopf
  (Schalter-Token, Sequenz, Epoche, Flags), was er sagt, und seine Bytes.
- **In Worten, mit den Namen aus dem Projekt**:
  - eine Einstellung: `Board 3 · PWM output GPIO 24 (Ball Release (output 1)): max pulse time
    = 150 ms`, und ihre Bestätigung `→ accepted`;
  - ein Ausgabe-Frame: die eingeschalteten Spulen und Lampen mit Namen, die GI-Stufen, und was
    sich seit dem vorigen Frame des Hosts geändert hat;
  - ein Schalter-Frame: die geschlossenen Schalter mit Namen, und was sich geändert hat;
  - ein Mapping-Frame: welches Gerät ein Bit ist.
- Diese Texte sind englisch, wie die Protokollnamen.
- `Bus` blendet die Spuren aus; der Simulator meldet die Frames dann nicht mehr.

**Zurück in der Zeit.** Ein Klick auf das Lineal holt Spielfeld und Verkabelung zu diesem
Moment.

- Sie zeigen Lampen, LED-Farben, Ausgänge und Schalter, wie sie damals waren, aus den
  aufgezeichneten Änderungen.
- Die Werkzeugleiste sagt `Bei … s` statt `Live`.
- `Zurück zu live` oder `Esc` in der Zeitleiste zeigt wieder die Maschine jetzt.
- Das geht, während der Lauf weitergeht, und nach `Stopp`.

**Ein Zeitfenster.** Zieh auf dem Lineal, um eines zu wählen. `Bus im Zeitfenster` unter den
Spuren fasst seinen Bus links zusammen, oben seine Kanten und eine Überschrift, darunter eine
Tabelle der Kennzahlen (was schiefging, rot) und eine der Frames je Sender und Typ:

- Frames und Bytes, und wie belegt die Leitung war;
- den Host-Zyklus (von einem Ausgabe-Frame zum nächsten) und die Schalterkette (vom Ende des
  Ausgabe-Frames bis zur Antwort des letzten Boards), kleinster, Mittel und größter Wert;
- Kollisionen, beschädigte Frames und Rauschen;
- die längste Pause, und die Pausen über 10 ms;
- die Frames, die der Ansicht fehlen, rot: der Rechner war zu beschäftigt, um jeden Frame
  anzunehmen. Der Simulator wartet nicht auf die Ansicht, der Bus lief also weiter wie zuvor;
  Pausen und Zyklen in dieser Strecke sind Lücken der Ansicht, nicht des Busses;
- Frames und Bytes je Sender und Typ.

**Der Host-Zyklus** hängt von `OutputFrameFixedRate` in den Laufzeit-Einstellungen der Variante
ab:

- **Aus** (die Voreinstellung): der Host wartet nach jeder Schalterkette das ganze
  `OutputFrameIntervalMs`. Ein Zyklus ist das Intervall plus der Ausgabe-Frame plus die Kette:
  mit fünf Boards und 4 ms etwa 7,5 ms, 130 Frames je Sekunde. Die Pause vor jedem
  Ausgabe-Frame ist das Intervall.
- **An**: ein Frame alle `OutputFrameIntervalMs`, die Kette darin. Mit fünf Boards ein Zyklus
  von 4 ms, 250 Frames je Sekunde. Die Pause nach der Kette ist der Rest des Intervalls, nie
  weniger als `OutputFrameMinGapUs`.

Der Bus der Maschine zeigt dasselbe mit einem Logikanalysator (ppuc `docs/BUS_MEASUREMENT.md`);
dort messen, bevor `OutputFrameFixedRate` an bleibt.

**Das Fenster ändern** geht mit der Maus:

- Zieh eine Kante, um sie zu verschieben, an ihrem Griff auf dem Lineal oder irgendwo
  entlang; nahe einer Kante wird der Mauszeiger zum Doppelpfeil.
- Zieh das Band auf dem Lineal, um das ganze Fenster zu verschieben.
- Mit Umschalt rastet eine Kante am Anfang des nächsten Frames ein.
- `Von` und `bis` nehmen die Zeiten als Zahlen.
- Ein Klick im Band holt die Ansichten weiter zu dieser Zeit; Ziehen auf dem Lineal außerhalb
  wählt ein neues Fenster.

Die Frames des Fensters stehen daneben, in Worten; der Tooltip hat alles. Ein Klick wählt
einen, und die Leiste rechts entschlüsselt ihn, zuerst was er sagt. `Als CSV exportieren...` und
`Als JSON exportieren...` schreiben sie alle. `Sichtbarer Teil` nimmt, was die Zeitleiste zeigt.

**Der ganze Lauf bleibt erhalten.** Zoomen und scrollen geht durch ihn hindurch:

- Das Mausrad zoomt um die Maus, von einer Mikrosekunde bis zum ganzen Lauf. Auf dem Trackpad
  mit zwei Fingern.
- Ziehen, Umschalt-Mausrad oder die Bildlaufleiste scrollen. `+` und `-` zoomen, `Pos1` zeigt
  den ganzen Lauf.
- `Dem Lauf folgen` hält die Gegenwart am rechten Rand. Zurückscrollen beendet es; ans Ende
  scrollen oder `Ende` startet es wieder.
- Die Maus zeigt die Zeit unter ihr. Ihr Tooltip nennt den Wert der Spur dort.

**Ursachen.** Eine Linie verbindet eine Ursache mit ihrer Wirkung.

- **Durchgezogen**: Das Board hat es selbst getan, etwa eine Schleuder, die ihr Fast-Switch
  auslöst, oder ein Puls, der endete.
- **Gestrichelt**: vermutlich über das Spiel, ein Ausgang, der kurz nach einem Schalter anging.

**Die Tabelle** (`Ereignisse`) darunter listet jedes Ereignis mit `seq`, Zeit, Board und Pin, Nummer und
Ursache. Wählst du eines, listet die Leiste, was daraus folgte, mit den Millisekunden. Ein Klick
auf eine Spur wählt ihr Bauteil, ein Klick auf eine ihrer Flanken dieses Ereignis.

Der Prüfstand von Hand treibt nur, was du anklickst; Spulen- und Lampentest, ein Lua-Spiel und
das ROM treiben die Ausgänge von selbst.

## Das Log eines Laufs

Jeder Lauf schreibt ein Log, einen eigenen Ordner:

- `ppuc-pinmame.log`: was ppuc-pinmame schrieb; beim Prüfstand `ppuc-bus.log`, was ppuc-bus
  schrieb.
- `ppuc-io-sim.log`: was der Board-Simulator schrieb.
- `events.jsonl`: jede Zeile der Zustands-Schnittstelle des Simulators, ein JSON-Objekt je
  Zeile, jeder Frame auf dem Bus eingeschlossen.

`Log-Ordner` öffnet den des letzten Laufs. Die Ordner liegen in den Anwendungsdaten des Tools,
unter `logs/virtual-machine/`, benannt nach dem Start des Laufs und dem, was lief. Die neuesten
20 bleiben erhalten.

## Im Lauf gefunden

Was der Lauf findet, steht rechts und, solange das Fenster offen ist, als Warnung in der Liste
Meldungen:

- ein gedrückter Schalter, den kein Board bedient,
- ein Ausgang, der länger als eine Sekunde mit voller Leistung an bleibt (nichts begrenzt ihn,
  oder das Spiel hielt ihn),
- eine Einstellung, die ein Board ablehnte, mit Namen (`PWM output 3, max pulse time 0`), ein
  Fehler, den ein Board meldete, ein Absturz der Firmware eines Boards,
- auf dem Bus verlorene Bytes,
- beschädigte Frames und Kollisionen: Der Host sendete, während ein Board noch antwortete. Jedes
  Board hört denselben beschädigten Frame, darum melden es alle zugleich. Im Simulator kann ein
  ausgelasteter Rechner die Antwort eines Boards verzögern; vor der Fehlersuche mit weniger
  Last noch einmal laufen lassen,
- eine Spule, deren Fast-Switch ein Eingang eines anderen Boards ist: Sie löst nie aus.

## Was nicht die Maschine ist

Der Simulator führt den Code der Boards aus, nicht ihre Elektronik. Spulenstrom, Spannungsabfall
und Störungen auf dem Bus gibt es dort nicht. Eine Schleuder feuert im Attract-Modus nicht, wie in
der Maschine: Das Spiel schaltet die Fast-Switches der Boards erst mit einem Spiel ein.
