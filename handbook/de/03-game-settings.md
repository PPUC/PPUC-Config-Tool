# Spieleinstellungen

Die eigenen Einstellungen des Spiels stehen unter `Einstellungen` oben im Baum, je eine Seite. Das
Spiel selbst (der oberste Eintrag des Baums) hat die wichtigsten: Titel, Plattform, ROM, Engine,
den Schalter der Münztür, die Game-On-Spule, ob die Boards die Flipper steuern, und den seriellen
Port.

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

Jede Einstellung, die ppuc-pinmame aus der `ppuc.ini` des Spielordners liest, nach Abschnitten.
Eine leer gelassene Einstellung wird nicht geschrieben, und ppuc nimmt seinen eigenen
Standardwert; der graue Text ist der Wert, den die Referenzdatei von ppuc als Beispiel angibt, und
das ist oft der Standardwert. Fahr mit der Maus über eine Einstellung, um zu sehen, was sie
bewirkt.

Ein aus config-tool importiertes Spiel hat jede Einstellung geschrieben, mit den Standardwerten
von config-tool, weil config-tool sie alle geschrieben hat. Einstellungen in der Datei, die die
Referenz von ppuc nicht kennt, stehen am Ende, unter `Nicht in ppucs Referenz`.
