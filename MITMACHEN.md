<p align="center"><img src="bilder/banner-mitmachen.de.webp" width="100%" alt="Mitmachen: Kaputtmachen ist eine Aufgabe. Rechts bauen zwei Roboter einen Mast."></p>

# Mitmachen

*[Read this in English](MITMACHEN.en.md). Issues and pull requests in English are welcome.*

Das Projekt ist am Anfang. Am meisten hilft gerade, wenn du es auf deinem Rechner baust und schreibst, wo es hakt. Das hat außer uns noch niemand probiert.

<h2><a id="so-kommt-ein-beitrag-hinein"></a><img src="bilder/look/mitmachen-gruen.de.webp" width="100%" alt="So kommt ein Beitrag hinein: 1. Aufgabe nehmen oder aufmachen. 2. Klein bleiben. 3. Tests fahren. 4. Ein eigener Fehler gehört dazu."></h2><!-- ## So kommt ein Beitrag hinein -->

1. Schreib in ein Issue, was du vorhast, bevor du viel Zeit hineinsteckst.
2. Eine Sache je Pull Request.
3. Fahr `python werkzeug/igu.py test`, ohne Figuren mit `--ohne-figuren`, und häng die Ausgabe an. Nimm vorher deinen Benutzernamen und private Pfade heraus, die stehen in den Berichten.
4. Wer etwas Neues prüft, baut auch eine Sabotage ein, also einen absichtlichen Fehler, den der Test finden muss. Warum, steht in [prozess/FALLEN.md](prozess/FALLEN.md) unter 155.

<h2><a id="was-dabeistehen-muss"></a><img src="bilder/look/mitmachen-1.de.webp" width="100%" alt="Was dabeistehen muss"></h2><!-- ## Was dabeistehen muss -->

- **Herkunft:** Was ist von dir, was von anderen, unter welcher Lizenz? Mit `git commit -s` bestätigst du, dass du es beitragen darfst ([Developer Certificate of Origin](https://developercertificate.org/)). Name und Mailadresse werden damit öffentlich, die noreply-Adresse von GitHub geht auch.
- **KI:** Schreib dazu, ob und wobei dir eine geholfen hat. Das ist erlaubt. Wir arbeiten selbst so.

<h2><a id="was-wir-nicht-annehmen"></a><img src="bilder/look/mitmachen-2.de.webp" width="100%" alt="Was wir nicht annehmen"></h2><!-- ## Was wir nicht annehmen -->

- Code oder Dateien aus Epics Vorlagen, aus Fab, Megascans oder MetaHuman
- GPL und CC BY-SA
- Figuren nach echten Menschen ohne deren schriftliche Zusage. Die Karikaturen der Mächtigen zeichnen nur wir
- Schusswaffen, Gewalt gegen Menschen, Anleitungen zum Beschädigen echter Kameras

Fremde `.uasset`-Dateien, `*.Build.cs`, `.uproject` und Python-Skripte laufen bei uns nur in einer getrennten Umgebung. Rechne damit, dass das dauert.

<h2><a id="sicherheitslücke-gefunden"></a><img src="bilder/look/mitmachen-3.de.webp" width="100%" alt="Sicherheitslücke gefunden?"></h2><!-- ## Sicherheitslücke gefunden? -->

Bitte nicht als offenes Issue. Auf GitHub unter **Security → Report a vulnerability** melden, dann sehen nur wir es.
