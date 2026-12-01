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
