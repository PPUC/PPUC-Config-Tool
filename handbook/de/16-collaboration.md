# Zusammen arbeiten

Jemand anderes kann an den Regeln eines Custom Games arbeiten und sie spielen, ohne die Maschine
und ohne Visual Pinball X zu installieren: VPX läuft im Browser.

Dafür brauchen die anderen zwei Dinge von dir:

- **Die Regeln** aus einem privaten Git-Repository. Dort ändern sie alle.
- **Den Tisch** als kleine Datei, die du selbst weitergibst. Er liegt nicht im Repository.

`Datei -> Zusammen an Regeln arbeiten...` führt durch die folgenden Schritte, mit einem Knopf für
jeden. Das Tool führt selbst kein Git aus und meldet sich nirgends an.

## Einrichten

1. **Projektordner:** Das Projekt muss einer sein, mit jeder Regel in einer eigenen Datei. Ist es
   das nicht, `Als Projektordner speichern...`.
2. **Privates Git-Repository:** Liegt das Projekt schon in einem mit dem Remote `origin`, steht
   dessen Adresse da. Sonst:
   - `Neues Repository auf GitHub...` öffnet GitHub. Wähle **Private** und lass das Repository
     leer.
   - Trage seine Adresse in das Feld ein und führe die Befehle darunter aus, oder mach dasselbe
     mit GitHub Desktop.
   - `tables/` kommt nie ins Repository. Sieh vor dem ersten Push nach, was sonst dabei ist, etwa
     Handbücher und Medien im Projekt.
3. **Einladen:** `Auf GitHub einladen...` öffnet die Seite, auf der du Personen über ihren
   GitHub-Namen hinzufügst. Sie können das ganze Projekt lesen und ändern.
4. **Der Tisch:** Wähle die Variante und dann `Tischpaket erstellen...`. `Ohne Packs` lässt die
   PUP- und AltSound-Packs weg, die man für die Arbeit an den Regeln nicht braucht. Gib das Zip
   selbst weiter, etwa über deinen Cloud-Speicher. Tische und Medien stammen oft von anderen: Frag
   nach, bevor du sie weitergibst.
5. **Ausprobieren:** Mach einmal, was die anderen tun werden (nächster Abschnitt).
6. **Weitergeben:** `Text kopieren` kopiert eine Anleitung für die anderen, mit der Adresse des
   Repositorys. Setze den Link zum Tischpaket ein.

Ein neues Tischpaket ist nur nötig, wenn sich Tisch, Verdrahtung oder Scoreboard geändert haben.

## An den Regeln arbeiten

In Chrome oder Edge:

1. Klone das Repository und lade das Tischpaket herunter. Lass es gezippt.
2. Öffne [VPX im Browser](https://ppuc.github.io/vpinball-web/).
3. `PPUC rules from a project`: Wähle den Ordner des Repositorys. Die Seite spielt die Regeln der
   Variante von dort statt der im Paket. Nichts wird hochgeladen.
4. `Open table file`: Wähle das Paket. `5` ist eine Münze, `1` startet ein Spiel.

So änderst du eine Regel:

1. Erst pullen, damit du die neuesten Regeln hast.
2. Ändere die `.lua`-Datei der Regel in `project/rules` und speichere sie. Das Config Tool geht
   auch, und mit ihm legst du neue Regeln an.
3. Verlasse den Tisch. `PPUC rules again` nimmt das Projekt noch einmal, dann öffne den Tisch
   wieder.
4. Committen und pushen.

Firefox und Safari lesen den Ordner einmal: Wähle ihn nach einer Änderung neu.

## Die Änderungen holen

Pullen, ob das Projekt offen ist oder nicht. Das Tool bemerkt die geänderten Dateien und liest das
Projekt neu ([Projektdateien](02-project-files.md)). Sieh dir die Prüfungen unter Meldungen an,
bevor die Regeln auf die Maschine kommen.
