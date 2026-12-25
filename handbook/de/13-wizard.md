# Neues Spiel aus der Anleitung

`Datei -> Neues Spiel aus der Anleitung...` baut ein ganzes Spiel aus den Tabellen der
Betriebsanleitung, wie es der Assistent von config-tool getan hat: Boards, Schalter, Spulen mit
ihrer Leistung und ihren Pulszeiten, Flipper mit ihren Tasten und End-of-Stroke-Schaltern,
Lampen, Flasher und GI als LEDs, und wo sie auf dem Spielfeld sind.

1. Wähle die Plattform und `Prompt kopieren`.
2. Öffne einen AI-Chat, hänge die Seiten Switch Matrix, Lamp Matrix und Solenoid/Flashlamp Table
   der Anleitung an (und die Lagepläne, wenn die Anleitung welche hat) und füge den Prompt ein.
3. Füge das JSON ein, mit dem der Chat antwortet, oder lade eine JSON-Datei mit
   `Datei laden...`. Alles, was dieses JSON erzeugt, taugt: Das Format ist der Vertrag.
4. Füge die Lagepläne hinzu, falls es welche gibt: Sie werden zu den Bildern der Spielfeld-Seite,
   mit den Ecken des Spielfelds, die der Chat gelesen hat.
5. `Prüfen` liest das JSON. Was nicht verwendet werden kann, wird aufgelistet, jeweils mit der
   Stelle, wo es steht (`coils[3] ("Knocker") has solenoid type ...`); korrigiere das JSON und
   prüfe erneut.
6. Die Vorschau zeigt, was angelegt wird: die Boards mit dem, was auf jedem ist, die Flipper
   (jeder auf einem Board), und was man wissen sollte: Annahmen, die das Tool treffen musste,
   ausgelassene Geräte, Motoren ohne maximale Pulszeit.
7. `Spiel erzeugen` öffnet es, noch nicht gespeichert. Prüfe die Nummern gegen die Anleitung: Sie
   bestimmen, was wo verkabelt wird. Dann speichere es.

Wie die Geräte auf die Boards verteilt werden, folgt config-tool: nach ihrer Position auf dem
Spielfeld, wo es eine gibt, Jets und Slingshots auf eigenen Boards, Taste, End-of-Stroke-Schalter
und Wicklungen jedes Flippers auf einem Board. Das JSON wird im Projekt aufbewahrt, so kann das
Spiel aus einer korrigierten Fassung neu gebaut werden.

Was das Tool selbst setzt:

- **Den Kanal eines Flippers** bestimmen seine Spulennummern, nicht wo er sitzt: Seine Taste und
  sein End-of-Stroke-Schalter sind die, die das ROM für diesen Kanal liest. Der obere linke
  Flipper von Road Show hängt am oberen rechten Kanal von WPC (33/34, Taste 116); er behält den
  Namen, den das JSON ihm gibt.
- **Was WPC für jede Maschine festlegt**: den Game-On-Solenoid (31), den Münztür-Schalter (22,
  wenn die Schalterliste ihn hat) und dass die Boards die Flipper ansteuern.
- **Spulen, die ohne Spiel arbeiten**: jede Spule und jeder Motor, die das ROM selbst ansteuert,
  damit es nach dem Spiel seine Locks leeren kann. Nicht die Flipper, Slings und Bumper.
- **Die Nummern von PinMAME**: Eine auf PPUC umgerüstete Maschine hat kein Zusatz-Treiberboard,
  alles liegt auf den io-boards. Das ROM und die VPX-Tische steuern seine Ausgänge aber weiter
  an, deshalb behalten sie die Nummern von PinMAME: Das 8-Treiber-Board von WPC, in der
  Anleitung 37-44, wird zu 51-58. Das JSON trägt die Nummern der Anleitung.
- **Flasher als LEDs**: Jeder Flasher bekommt 3 LEDs nebeneinander in seinem Strang, alle über
  seine Nummer geschaltet; `leds` am Flasher gibt eine andere Anzahl (eine Kuppel braucht oft
  5). Eine echte Flasher-Lampe an einem PWM-Ausgang ist möglich, aber der Assistent plant keine;
  die kommt von Hand dazu.
- **Spulen an Flasher-Treibern**: Manche Spiele treiben ein Gate oder einen Auswerfer über
  einen Flasher-Treiber (bei Congo der Map Eject und die Gates). Die Tabelle sagt Flasher, die
  Teilenummer nennt eine Spule: Der Prompt macht daraus eine Spule. Ein Paar im Flipper-Block,
  das einen Pfosten oder einen Auswerfer treibt, sind zwei Spulen, kein Flipper; jede
  Flipper-Wicklung steht außerdem unter `coils`.
- **Vorsichtige Werte**, an der Maschine anzupassen: Eine Spule mit `held` (ein Diverter, ein
  Gate, ein Lock-Pin) bekommt 50 ms volle Leistung, dann 64 von 255 für höchstens zwei Sekunden;
  ein Motor läuft mit 64 von 255, oder mit der Leistung für seine `voltage` auf der 48-V-Schiene
  der Spulen, wenn die Anleitung sie nennt; eine Sling oder ein Bumper bekommt 30 ms Kick und
  100 ms Abkühlzeit. Die Vorschau listet jede davon.

Auf der Kommandozeile baut `ppuc-config wizard <devices.json> <new.ppuc | Projektordner>
[--title TITEL]` das Spiel aus dem JSON und speichert es, mit dem Original-ROM als Variante.
