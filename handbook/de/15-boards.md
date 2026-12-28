# Boards

`Ausführen -> Boards...` spricht mit den IO-Boards selbst: am Kabinett über einen
USB-RS485-Adapter, am Schreibtisch mit dem Board-Simulator.

Es zeigt, welche Boards antworten und was auf ihnen läuft. Es aktualisiert ihre Firmware,
probiert Schalter, Spulen, Lampen und LEDs aus und vergleicht die Boards mit denen des Projekts.

## Was es braucht

- **ppuc-bus**, ein Programm, das mit ppuc kommt. Es wird neben ppuc-pinmame gefunden, also
  ppuc-pinmame in den Einstellungen unter Ausführen wählen.
- **Für den Simulator** `ppuc-io-sim`, wie für die [Virtuelle Maschine](14-virtual-machine.md).
- **Ein Projekt** für Prüfstand und Vergleich. Suchen und Aktualisieren brauchen keins.

## Verbinden

1. Den **Port** wählen:
   - den seriellen Port des Adapters (`/dev/cu.usbserial...` unter macOS, `/dev/ttyUSB0` unter
     Linux, `COM3` unter Windows);
   - oder **Board-Simulator**: er betreibt die Boards des Projekts, ohne Projekt zwei Boards.
2. `Verbinden`. Das Fenster durchsucht den Bus sofort.

**Ein Programm am Port.** Solange das Fenster verbunden ist, kann nichts anderes den Adapter
benutzen. `Ausführen -> Mit ppuc-pinmame spielen...` auf den Boards trennt das Fenster vorher.

**Unter Linux** braucht der Benutzer Zugriff auf den Adapter (die Gruppe `dialout`).

## Boards

Jede Adresse, die antwortet, mit:

- **ihrem Typ** (`IO_16_8_1`, `Opto_16`, ...; „nicht validiert“, wenn der Typ nie auf echter
  Hardware lief),
- **ihrer Firmware**, Version und Build,
- **warum sie zuletzt gestartet ist** (Einschalten, Watchdog, Firmware-Update, ...),
- **ihrem Gate**: ob die Hochspannung an und die Münztür geschlossen ist,
- **ihren Zählern**: empfangene Frames, CRC-Fehler.

`Diagnose` zeigt die eigenen Zähler des gewählten Boards (Firmware 0.5.7 oder neuer).

## Firmware

**Woher die Images kommen.**

- **Ein Ordner**: das neueste Image jedes Typs darin. Vorgabe ist der Ordner `firmware/` von
  ppuc, die Images, mit denen ppuc gebaut wurde.
- **Eine Datei**: ihr Name muss Typ und Version sagen, `IO_16_8_1-0.5.12.uf2`. Jeder andere Name
  wird abgelehnt, denn der Typ entscheidet, auf welches Board das Image darf.

`Prüfen` zeigt, was ein Update mit jedem Board täte:

| | |
|---|---|
| **wird aktualisiert** | das Image ist neuer |
| **aktuell** | nichts zu tun |
| **kein Image für seinen Typ** | der Ordner hat keins |
| **hat neuere Firmware** | nur mit *Ältere Firmware erlauben* |
| **ein anderer Build derselben Version** | nur mit *Anderen Build derselben Version erlauben* |
| **lief nie auf echter Hardware** | nur mit *Boardtypen erlauben, die nie auf echter Hardware liefen* |
| **hat keine Version gemeldet** | nie: über USB flashen |

Die drei Kästchen sind bei jedem Öffnen des Fensters aus. Sie sind Entscheidungen für dieses
Update, keine Einstellungen. Die Regeln sind die von ppuc-pinmame (`AllowFirmwareUpdate` und die
anderen in der ppuc.ini), derselbe Code.

`Ausgewählte aktualisieren` oder `Alle aktualisieren` aktualisiert die Boards nacheinander:

- jedes Board wird direkt vor seiner Übertragung noch einmal gefragt;
- ein Balken zeigt den Fortschritt;
- das Board startet mit dem neuen Image neu, und das Fenster zeigt die Version, mit der es
  zurückkommt.

**Die Maschine während eines Updates nicht ausschalten.** Ein Board, das beim Schreiben seines
Flash unterbrochen wird, lässt sich nur noch per USB-Kabel retten.

## Prüfstand

`Prüfstand starten` konfiguriert die Boards mit dem Projekt, wie ein Spiel es täte, und lässt
dich sie von Hand bedienen:

- **Schalter** zeigen offen oder geschlossen, sobald sie sich ändern.
- **Spulen**: `Pulsen` oder ein Doppelklick.
- **Lampen**: an und aus; `Farbe...` und `Konfigurierte Farbe` für LED-Lampen.
- **GI**: ein Strang und seine Stufe (0 bis 8).

**Sicher gebaut.** Die Grenzen setzt ppuc-bus, nicht nur das Fenster:

- eine Spule wird nur gepulst, nie gehalten;
- der Puls ist ihre maximale Pulszeit, höchstens 100 ms; 30 ms ohne eine;
- immer nur eine Spule, und eine halbe Sekunde zwischen zwei Pulsen einer Spule;
- ein Flipper, den sein Board fährt (`boardFlippers`), wird gepulst wie jede Spule, sein Knopf wird
  nur angezeigt;
- `Alles aus`, `Prüfstand beenden`, Trennen und Schließen des Fensters schalten alles aus.

Das Gate der Boards entscheidet weiterhin: bei offener Münztür bleibt die Hochspannung aus, und
Spulen bewegen sich nicht.

## Vergleich

Die gefundenen Boards gegen die des Projekts, eine Zeile pro Adresse:

- **vorhanden**: wie konfiguriert;
- **fehlt**: konfiguriert, stumm;
- **anderer Typ**: das Board ist nicht der Typ, den das Projekt ihm gibt;
- **nicht im Projekt**: antwortet, aber das Projekt hat kein solches Board;
- **virtuell**: vom Host gespielt, stumm wie es sein soll.

Firmware, die älter ist als die von ppuc mitgebrachte, und Firmware, die zu alt ist für das, was
die Regeln nutzen (GI-Farben 0.5.9, das Umschalten eines Fast Flip 0.5.10, Lampenfarben 0.5.11)
oder für LEDs, die drei Lampen mischen (0.5.16, mit Mischfarben 0.5.11 auf jedem Board), stehen
auch dort.

Was nicht stimmt, steht auch in den **Meldungen**, solange das Fenster verbunden ist. Ein
Doppelklick öffnet das Board im Hauptfenster.

## Am Kabinett

Der Simulator antwortet wie die Boards, nimmt ein Image aber an und wirft es weg. Was nur eine
echte Maschine zeigt:

- dass der Adapter aufgeführt wird und jedes Board bei 250000 Baud antwortet;
- wie lange ein Update dauert, und die neue Version danach;
- Spulen mit eingeschalteter Hochspannung, und abgelehnt bei offener Münztür;
- LED-Farben und GI an den echten Strängen.
