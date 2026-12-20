<p align="center"><img src="bilder/banner-liesmich.de.webp" width="100%" alt="So läuft’s: bauen und starten. Rechts die Figur auf der Treppe der Teststrecke."></p>

# Bauen und starten

*[Read this in English](LIESMICH.en.md)*

Das Spiel ist mit Unreal Engine 5.9 gebaut. Worum es darin geht, steht auf der [Startseite](README.md). Stand: Man rennt. Eine Figur geht, läuft, sprintet und springt über eine Teststrecke mit Slalom, Rampe, Treppe und Lücke. Daneben steht ein dunkler Waschraum mit einem offenen Schaltkasten. Wer den Draht richtig steckt, macht die erste Lampe an.

<h2><a id="steuerung"></a><img src="bilder/look/liesmich-1.de.webp" width="100%" alt="Steuerung"></h2><!-- ## Steuerung -->

| Was | Tastatur und Maus | Gamepad |
|---|---|---|
| Laufen | W A S D oder Pfeile | linker Stick, leicht gedrückt geht er |
| Umsehen | Maus | rechter Stick |
| Sprinten | Umschalt links halten | rechter Trigger halten, oder linken Stick drücken |
| Gehen | Strg links halten | |
| Springen | Leertaste | untere Taste |
| Zurück zum Start | R | linke Sondertaste |
| Zum Waschraum | L | |
| An den Schaltkasten und wieder weg | E, weg auch mit Escape | |
| Draht ziehen, am Kasten | linke Maustaste halten | |
| Figur wechseln, nur mit den Netzen der Figuren | F | |
| Tabelle neu laden | T | |
| Beenden | Escape | |

<h2><a id="am-laufgefühl-drehen-ohne-code"></a><img src="bilder/look/liesmich-2.de.webp" width="100%" alt="Am Laufgefühl drehen, ohne Code"></h2><!-- ## Am Laufgefühl drehen, ohne Code -->

**Training:** Die Zeile `Training` geht von 0 bis 100. Ohne Training rennt er 7 m/s, voll trainiert zeitweise 10 m/s. Wie lange, sagen die Zeilen `Puste…`. Danach bleibt der normale Sprint, bis er wieder zu Atem gekommen ist.

Alle Werte stehen in `Content/Daten/Bewegung.csv`, jede Zeile mit Einheit und Erklärung. Im fertigen Spiel liegt sie unter `Paket/Windows/IgoultraUniversum/Content/Daten/`. Wert ändern, speichern, im Spiel T drücken. Komma und Punkt gehen beide.

Wird neu gepackt, fragt das Werkzeug vorher, ob deine geänderte Tabelle gelten soll. Eine Sicherung legt es immer an.

<h2><a id="bauen-und-prüfen"></a><img src="bilder/look/liesmich-3.de.webp" width="100%" alt="Bauen und prüfen"></h2><!-- ## Bauen und prüfen -->

Gebraucht werden:
- Windows, Unreal Engine 5.9 und Visual Studio 2022 mit C++ (Compiler 14.44.35211 oder neuer aus dieser Reihe)
- Python 3, dazu ffmpeg im Suchpfad für `start`, `probe` und `clip`
- mindestens 50 GB freier Platz, für `clip` 60 GB. Darunter bricht das Werkzeug ab
- beim Packen mindestens 4,5 GB freier Arbeitsspeicher, beim Testen 3,5 GB

```
python werkzeug/igu.py bauen      Editor-Fassung übersetzen
python werkzeug/igu.py test       Tests ohne Fenster fahren
python werkzeug/igu.py paket      fertiges Spiel nach Paket/ bauen
python werkzeug/igu.py start      fertiges Spiel starten wie per Doppelklick, ein Bild machen, beenden
python werkzeug/igu.py probe      ein Autopilot läuft die Strecke, gemessen wird die Bildrate
python werkzeug/igu.py clip       dieselbe Runde als Video
```

Liegt Unreal woanders, die Umgebungsvariable `IGU_UE` auf den Ordner `UE_5.9` setzen.

Welche Compiler-Version wirklich installiert ist, steht in den Eigenschaften von `cl.exe`. Der Ordnername `14.44.35207` bleibt auch bei neueren Fassungen gleich.

Immer nur einen Bau gleichzeitig laufen lassen. `paket` wartet nicht auf einen anderen, sondern bricht ab.

**Noch nicht geprüft:** Bau und Start auf einem fremden Rechner, die Shipping-Fassung und ein echtes Gamepad in der Hand.

<h2><a id="ohne-figuren"></a><img src="bilder/look/liesmich-gruen.de.webp" width="100%" alt="Ohne Figuren: Häng an jeden Befehl außer bauen den Schalter --ohne-figuren an."></h2><!-- ## Ohne Figuren -->

Dateien von Epic brauchst du außer der Engine selbst keine. Wir dürfen sie nicht verteilen, darum liegt hier auch keine.

Die Netze der Figuren und ihr Skelett liegen nicht in diesem Repo. Häng darum an jeden Befehl außer `bauen` den Schalter an:

```
python werkzeug/igu.py test --ohne-figuren
python werkzeug/igu.py paket --ohne-figuren
python werkzeug/igu.py clip --ohne-figuren
```

Dann steht ein Klotz in richtiger Größe da. Er läuft, sprintet und springt, hat aber keine Arme und Beine. Ein Teil der 33 Tests meldet deshalb nur „übersprungen“, denn ohne Figur gibt es keine Füße und Hände zu messen. Die Bewegungsclips in `Content/Bewegung/` brauchen das Skelett und bleiben so ungenutzt.

Geprüft am 19.12.2026 mit einem frischen Klon auf unserem eigenen Rechner: bauen, testen, packen und eine Runde im fertigen Spiel. `start` und `probe` sind so noch nicht gelaufen. Für den Stand vom 20.12.2026 mit Waschraum steht dieser Nachweis noch aus.

<h2><a id="woher-die-bewegungen-kommen"></a><img src="bilder/look/liesmich-4.de.webp" width="100%" alt="Woher die Bewegungen kommen"></h2><!-- ## Woher die Bewegungen kommen -->

Stehen, Gehen, Laufen und Sprint beruhen auf Aufnahmen echter Menschen: Open Motion Project, ACCAD, The Ohio State University, Lizenz [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). Wir haben sie auf unser Skelett übertragen, geglättet und zur Schleife geschnitten. Einzelheiten stehen in `Quellen/ACCAD_OpenMotion/HERKUNFT.md`.

Springen stammt aus der „Universal Animation Library“ von Quaternius, CC0, siehe `Quellen/Quaternius_UAL1/HERKUNFT.md`. Schrittlänge, Schrittfrequenz, Fußaufsatz und Hände rechnet das Spiel selbst, im Sprint auch Arme und Brust.

<h2><a id="lizenz"></a><img src="bilder/look/liesmich-5.de.webp" width="100%" alt="Lizenz"></h2><!-- ## Lizenz -->

Eigener Code: Apache 2.0, siehe `LICENSE`. Geschichte, Namen, Figuren und alles in `bilder/` bleiben vorbehalten. Unreal Engine gehört Epic Games und hat eine eigene Lizenz.
