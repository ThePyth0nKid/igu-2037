# IGU 2037

Das Spiel, gebaut mit Unreal Engine 5.9. Stand: Man rennt. Eine Figur geht, läuft, sprintet und springt über eine Teststrecke mit Slalom, Rampe, Treppe und Lücke.

## Steuerung
| Was | Tastatur und Maus | Gamepad |
|---|---|---|
| Laufen | W A S D oder Pfeile | linker Stick, leicht gedrückt geht er |
| Umsehen | Maus | rechter Stick |
| Sprinten | Umschalt links halten | rechter Trigger halten, oder linken Stick drücken |
| Gehen | Strg links halten | |
| Springen | Leertaste | untere Taste |
| Zurück zum Start | R | linke Sondertaste |
| Tabelle neu laden | T | |
| Beenden | Escape | |

## Am Laufgefühl drehen, ohne Code
**Training:** Die Zeile `Training` geht von 0 bis 100. Ohne Training rennt er 7 m/s, voll trainiert zeitweise 10 m/s. Wie lange, sagen die Zeilen `Puste…`. Danach bleibt der normale Sprint, bis er wieder zu Atem gekommen ist.

Alle Werte stehen in `Content/Daten/Bewegung.csv`, jede Zeile mit Einheit und Erklärung. Im fertigen Spiel liegt sie unter `Paket/Windows/IgoultraUniversum/Content/Daten/`. Wert ändern, speichern, im Spiel T drücken. Komma und Punkt gehen beide.

Wird neu gepackt, fragt das Werkzeug vorher, ob deine geänderte Tabelle gelten soll. Eine Sicherung legt es immer an.

## Bauen und prüfen
Gebraucht werden Windows, Unreal Engine 5.9, Visual Studio 2022 mit C++ (Compiler 14.44.35211 oder neuer aus dieser Reihe) und Python 3.

```
python werkzeug/igu.py bauen      Editor-Fassung übersetzen
python werkzeug/igu.py test       Tests ohne Fenster fahren
python werkzeug/igu.py paket      fertiges Spiel nach Paket/ bauen
python werkzeug/igu.py probe      ein Autopilot läuft die Strecke, gemessen wird die Bildrate
python werkzeug/igu.py clip       dieselbe Runde als Video
```

Liegt Unreal woanders, die Umgebungsvariable `IGU_UE` auf den Ordner `UE_5.9` setzen.

Welche Compiler-Version wirklich installiert ist, steht in den Eigenschaften von `cl.exe`. Der Ordnername `14.44.35207` bleibt auch bei neueren Fassungen gleich.

**Noch nicht geprüft:** Bau und Start auf einem fremden Rechner, Bau ohne den Ordner `Content/`, die Shipping-Fassung und ein echtes Gamepad in der Hand.

## Ohne Figuren
Die Netze der Figuren liegen nicht in diesem Repo. Tests dann mit `--ohne-figuren` fahren. Fehlt ein Netz, steht ein Klotz in richtiger Größe da, und das Spiel läuft trotzdem.

## Woher die Bewegungen kommen
Stehen, Gehen, Laufen, Sprint und Springen stammen aus der „Universal Animation Library“ von Quaternius, CC0, siehe `Quellen/Quaternius_UAL1/HERKUNFT.md`. Schrittlänge, Schrittfrequenz, Haltung, Arme und Hände rechnet das Spiel selbst, nach Messwerten echter Läufer.

## Lizenz
Eigener Code: Apache 2.0, siehe `LICENSE`. Geschichte, Namen und Figuren bleiben vorbehalten. Unreal Engine gehört Epic Games und hat eine eigene Lizenz.
