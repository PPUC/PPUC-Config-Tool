# Erste Schritte

Das PPUC-Config-Tool erstellt das Spiel, das eine PPUC-Maschine spielt: die Boards und alles, was
an ihnen angeschlossen ist, die Einstellungen von `ppuc-pinmame`, die Spiele mit ihren Regeln und
Medien. Ein Projekt ist eine Maschine; die Spiele, die sie spielt, sind ihre Varianten.

**Neu mit den Boards von PPUC?** [Hello World mit einem Board](17-hello-world.md) geht vom leeren
Projekt bis zu einem Taster, der eine LED einschaltet, erst ohne Hardware, dann auf einem echten
Board.

## Ein neues Projekt

`Datei -> Neues Projekt` fragt, was du anlegen möchtest, und das Projekt beginnt als das:

- **Eine Maschine mit ihrem Original-ROM**: eine auf PPUC umgerüstete Maschine, deren ROM PinMAME
  spielt. Ihre Variante ist ein Original-ROM; trage das ROM auf ihrer Seite ein und füge die Datei
  auf ihrer Seite Medien hinzu.
- **Ein eigenes Spiel in Lua**: ein Custom Game, sein Spielablauf (`Spiel ohne ROM`) eingeschaltet.
- **Aus der Anleitung der Maschine**: der Assistent (Neues Spiel aus der Anleitung) legt Boards,
  Schalter und Spulen aus den Tabellen der Anleitung an.
- **Ein vorhandenes Spiel öffnen oder importieren**: `Datei -> Öffnen...`.

## Die Übersicht

Der eigene Eintrag eines Projekts im Baum, sein Name ganz oben, ist seine **Übersicht**, die beim
Öffnen erscheint: der Weg zu einem lauffähigen Spiel in vier Schritten.

1. **Maschine**: die Plattform und die Boards.
2. **Verkabelung**: die Schalter, Spulen, Flasher und LEDs auf den Boards.
3. **Spiele**: die Varianten, ein Original-ROM mit seinem ROM, ein Custom Game mit seinem
   Spielablauf.
4. **Testlauf**: es spielen, am Schreibtisch ohne Boards, auf den Boards über einen
   USB-RS485-Adapter oder ein Custom Game in Visual Pinball X.

Jeder Schritt sagt, was ihm noch fehlt (noch keine Boards, ein Original-ROM ohne sein ROM) und wie
viele Fehler und Warnungen die Prüfungen dort gefunden haben; `Öffnen` führt zum ersten davon oder
zum Ort des Schritts. Die Zahlen sind Links: Ein Klick auf `1 Fehler` oder `6 Warnungen` zeigt
im Bereich `Meldungen` nur diese und führt zum ersten; `Alle Meldungen zeigen` über der Liste zeigt
wieder alle. Ein Schritt, dem nichts fehlt und der keine Fehler hat, sagt `Erledigt`.

## Der Baum

- `Maschine` ([Maschine](04-machine.md)): die Plattform, die Anzeigen, der Ton, wie die Maschine
  läuft, das Spielfeld, die Verkabelung, die Medien und die Boards mit jedem Gerät darauf.
- `Varianten` ([Spiele](07-games.md)): die Spiele, jedes mit den Seiten, die seine Art braucht,
  seinen DIP-Schaltern und seinen Regeln ([Regeln](08-rules.md)).

## Was eine Seite zeigt

Eine Seite zeigt fett, was ein Spiel braucht, und dazu, was ändert, wie es sich spielt.
Experteneinstellungen (Pfade, Zeiten, Entprellung, Details der Darstellung) und die Seiten, die
ein Original-ROM selbst erledigt (Tilt, Ball Save), warten auf `Alle Einstellungen zeigen`, ein
Kästchen auf jeder Seite, die welche hat; eine Einstellung mit einem Wert wird immer gezeigt
([Bearbeiten](03-editing.md)). Diagnosen wie Debug-Ausgaben und Testmodi wählst du beim Spielen
für einen Lauf; sie werden nicht im Projekt gespeichert.

## Eine erste ROM-Umrüstung

1. `Datei -> Neues Projekt`, `Eine Maschine mit ihrem Original-ROM`, oder `Aus der Anleitung der
   Maschine`, damit Boards, Schalter und Spulen aus der Anleitung angelegt werden ([Neues Spiel
   aus der Anleitung](13-wizard.md)).
2. Auf `Maschine`: die Plattform; dann die Boards und darauf die Schalter und Ausgänge.
3. Unter `Anzeigen`: `Angeschlossen` bei jedem DMD der Maschine, und der Backbox-Bildschirm.
4. Die Variante: ihr ROM auf ihrer Seite, die ROM-Datei und Packs auf ihrer Seite `Medien`
   ([Medien](10-media.md)).
5. `Ausführen -> Mit ppuc-pinmame spielen...`, dann `Datei -> Auf USB-Stick exportieren...` für
   die Maschine ([Projektdateien](02-project-files.md)).

## Ein erstes Custom Game

1. `Datei -> Neues Projekt`, `Ein eigenes Spiel in Lua`.
2. Die Maschine wie oben, oder `Datei -> Variante hinzufügen aus...` in das Projekt einer
   Maschine, die schon eins hat.
3. `Spiel ohne ROM`: Bälle, Spieler, der Trog und die Shooter-Lane.
4. Regeln in Lua ([Regeln](08-rules.md)), Musik, Sounds und Folien ([Medien](10-media.md),
   [Folien](11-slides.md)).
5. Spiele es am Schreibtisch (`Am Schreibtisch` im Spielen-Dialog) oder in Visual Pinball X.
