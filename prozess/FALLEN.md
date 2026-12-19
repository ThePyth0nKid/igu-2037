<p align="center"><img src="../bilder/banner-fallen.de.webp" width="100%" alt="Fallen: Wir sind schon reingetreten. Rechts liegen kaputte Roboter auf der Straße."></p>

# Fallen

Was uns Zeit gekostet hat, damit es dich keine kostet. Alle aus Unreal Engine 5.9. Die Nummern laufen in unserer Werkstatt durch, darum beginnt die Liste bei 149.

## 149. Der Compiler-Ordner lügt: `14.44.35207` enthält 14.44.35215 (19.12.2026, M0 Etappe 1)
Unreal 5.9 sperrt MSVC 14.44.0 bis 14.44.35210. Der Ordner unter `VC\Tools\MSVC` heißt bei allen Fassungen von VS 17.14 `14.44.35207`, darum stand in drei Plänen ein nötiges Update. Unreals Bauwerkzeug liest aber die Produktversion aus `cl.exe` (`MicrosoftPlatformSDK.cs`, `IsValidToolChainDirMSVC`), und die ist 14.44.35215. Beleg im Bau-Log: „Using Visual Studio 14.44.35215 toolchain“. Vor jedem Compiler-Update die Eigenschaften von `cl.exe` lesen, nie den Ordnernamen.

## 150. Unreals Figuren schweben rund 2 cm, wenn das Netz nur um die halbe Kapselhöhe versetzt ist (19.12.2026, M0 Etappe 1)
`CharacterMovementComponent` hält die Kapsel beim Gehen 1,9 bis 2,4 cm über dem Boden. Der Test „Füße auf Bodenhöhe“ maß die Kapsel mit 3 cm Spielraum und war grün, während die Sohlen sichtbar schwebten. Netz um weitere 2,15 cm nach unten setzen und die Sohle des Netzes messen, nicht die Kapsel.

## 151. Der erste Start eines frischen Pakets steht 4,5 Sekunden (19.12.2026, M0 Etappe 1)
150 Shader-Zustände (PSO) entstehen erst im Spiel, keiner war vorbereitet. Beim ersten Beenden wartete das Spiel noch einmal rund 35 Sekunden darauf. Ab dem zweiten Start waren es 0,3 Sekunden. In einer Messung nach Uhrzeit landet der Aussetzer im Mittelwert (58 statt 139 Bilder je Sekunde). Anlauf nach Zeit UND Bildern zählen und den Aussetzer getrennt ausgeben. Vor fremden Testern muss er weg.

## 152. `-dumpmovie` mit `-benchmark -fps=30`: nach Spielzeit aufhören, nicht nach der Uhr (19.12.2026, M0 Etappe 1)
Das Speichern der Bilder schafft nur rund 5 Bilder je Sekunde. Eine Probe, die nach 10 Sekunden Uhrzeit endet, ergab 67 statt 360 Bilder. `FApp::UseFixedTimeStep()` ist dabei falsch, richtig ist `FApp::IsBenchmarking()`. Das erste Bild heißt `MovieFrame.png` ohne Nummer und sortiert sich vor alle anderen.

## 153. Ein skalierter Würfel zieht `WorldGridMaterial` mit (19.12.2026, M0 Etappe 1)
Auf 2.000 m gestreckt wurde das Raster zu verschmierten Flecken. Für Maßlinien echte dünne Netze legen.

## 154. Jeder Testlauf öffnete Epics MCP-Server auf Port 8000, also auf Nelsons Port (19.12.2026, M0 Etappe 1)
Die Engine liefert `bAutoStartServer=True` aus (`BaseEditorPerProjectUserSettings.ini`, Zeile 1025), und der Standardport ist 8000. Schon das Einschalten des Plugins in der `.uproject` reicht, auch `UnrealEditor-Cmd -game` startet ihn. Sechs Testläufe im Projekt hatten den Port für Sekunden offen. Der Code-Prüfer hat es im Log gefunden. Gegenmittel: `Config/DefaultEditorPerProjectUserSettings.ini` mit `bAutoStartServer=False` und `ServerPortNumber=8001`, und `igu.py` wird rot, sobald 8000 in einem Log steht. In jedem neuen Projekt mit diesem Plugin zuerst diese Datei anlegen.

## 155. Ein Test, der sein Maß aus dem Prüfling ableitet, schrumpft mit (19.12.2026, M0 Etappe 1)
Der Bodentest rechnete seine Messpunkte aus der Kantenlänge des Bodens. Mit 3 m Boden, ohne Linien und mit Klotz statt Figur meldete er GRÜN, gefunden von Team Rot. Maße im Test fest hinschreiben. Zu jedem Fund gehört eine eigene Sabotage (`igu.py test --sabotage boden|kante|linien|figur`), und das Werkzeug verlangt, dass genau der zuständige Test rot wird.

## 156. Unreal schreibt beim Bauen Fremdes ins Projekt (19.12.2026, M0 Etappe 1)
`AndroidFileServer` trug ein `SecurityToken` in `Config/DefaultEngine.ini` ein, das Packen legte `Build/Windows/FileOpenOrder/EditorOpenOrder.log` mit privaten Pfaden an. Beides wäre im offenen Repo gelandet. Plugin in der `.uproject` abschalten, Ordner ignorieren, vor jedem ersten Commit `git status` und die Config lesen.

## 157. Freie Laufclips sind gezeichnet, nicht gemessen: erst vermessen, dann verwenden (19.12.2026, M0 Etappe 2)
Quaternius UAL 1 (CC0) auf `IGU_SKELETT`: Der Sprint passt zu 8,7 m/s und lehnt den Rumpf 43 Grad vor, das Laufen passt zu 5,7 m/s und lässt das Becken 25 cm hüpfen, das Gehen passt zu 0,9 m/s. Menschen: 10 bis 20 Grad, 6 bis 10 cm. Die Ursache der buckligen Figur lag nicht in der Übertragung (nur +3 Grad), sondern in der Quelle. Quelle und Ziel mit demselben Maß messen, bevor man am Retarget dreht. `werkzeug/laufclips_auswerten.py` macht es für das Ziel.

## 158. Schrittlänge UND Schrittfrequenz anpassen, nicht nur die Abspielrate (19.12.2026, M0 Etappe 2)
Nur schneller oder langsamer abspielen ergibt Trippeln oder Zeitlupe. Weg in `IguLaufBild.cpp`: Doppelschritt aus Messwerten echter Läufer (Willer 2024: 4,5 m/s mit 1,54 m, 7 m/s mit 2,01 m je Schritt), Füße vor und zurück skalieren, Phase aus Tempo geteilt durch Schrittlänge. Im Stand den Ballen auf die Gerade „Mitte minus Doppelschritt mal Phase“ legen. Ergebnis: 124, 175 und 209 Schritte je Minute, am Boden 0 % Rutschen.

## 159. Füße nach dem Aufrichten des Rumpfs wandern mit dem Becken (19.12.2026, M0 Etappe 2)
Das Becken ist bei uns die Wurzel, die Beine hängen daran. Wer es dreht, muss die Fußziele aus der Pose VOR der Drehung nehmen. Der Rampentest fand es: Fußgelenk 6 statt 10 cm über dem Boden.

## 160. Im IGU-Skelett heißt „L“ die rechte Seite der Figur (19.12.2026, M0 Etappe 2)
Die Figur blickt nach +Y, `zehenL` liegt bei x = −10, und das ist in Unreal rechts. Bei Retarget und Beinlogik egal, solange man es durchhält. Bei Handtattoos, Uhr, Taschen und Kurvenneigung nicht. Vor Etappe 3 prüfen, welche Hand welche ist.

## 161. Ein Regler in der Tabelle kann wirkungslos sein, ohne dass es jemand merkt (19.12.2026, M0 Etappe 2)
`DrehenSprint` hing am Momenttempo. In der Kurve fiel er unter Sprinttempo, und sofort galt die schnelle Laufdrehung. Erst die Sabotage „drehen“ zeigte es: Alle Tests blieben grün. Jeder Wert, den Nelson drehen kann, braucht eine Sabotage, die ihn auf Unsinn stellt.

## 162. `PreUpdate` des Animations-Proxys läuft VOR `NativeUpdateAnimation` (19.12.2026, M0 Etappe 2)
Wer dort die Werte abholt, bekommt die des vorigen Bildes. Bei festen 60 Bildern ist der Versatz konstant und kein Test merkt es. Bei schwankender Bildzeit zittert der Fuß, je Millisekunde um 0,7 cm bei 7 m/s. Der Code-Prüfer fand es an der Messung: Standmitte bei Phase 0,032 statt 0. Werte am Ende von `NativeUpdateAnimation` selbst übergeben (`GetProxyOnGameThread`). Gangtests immer auch mit wechselnden Bildzeiten fahren (`FApp::SetFixedDeltaTime` je Bild). Danach: 0,0 bis 0,3 cm Rutschen statt 1,8.

## 163. F1 bis F5 schalten in Unreal Prüfansichten um, auch im gepackten Development-Spiel (19.12.2026, M0 Etappe 2)
`BaseInput.ini` belegt F5 mit `viewmode shadercomplexity`. Eigene Tasten nie auf F1 bis F5 legen. Die Tabelle lädt jetzt mit T.

## 164. Ein Stick bleibt im Test gedrückt, bis er seine Mitte meldet (19.12.2026, M0 Etappe 2)
`InputKey` mit Wert 1 und Wert 0 im selben Bild addiert sich zu 1. Die Null braucht ein eigenes Bild. Sonst laufen alle folgenden Tests mit gedrücktem Stick, und ein Messwert sieht gut aus, weil die Figur gar nicht dort war (Treppe: 0,6 statt 9,7 cm).

## 165. Fußziele auf Stufen in Weltkoordinaten glätten, nicht relativ zur Kapsel (19.12.2026, M0 Etappe 2)
Die Kapsel springt auf jeder Stufe um 17 cm. Glättet man den Abstand zur Kapsel, glättet man den Sprung in den Fuß hinein. Höhe je Fuß in der Welt merken, im Stand festhalten, Körper und Kamera mit einem Filter führen, der Ort und Steigung verfolgt. Kopf ruckt danach 2 bis 3 cm statt 10.

## 166. Grüne Tests und trotzdem „Rennen im Sitzen“ (19.12.2026, M0 Etappe 2)
Rutschen, Schrittzahl, Wippen und Haltung waren grün, ein KI-Agent ohne Vorwissen sah sofort gebeugte Knie. Ursache: Standzeit im Clip zu kurz, darum kein Abdruck. Läufer stehen bei 4,5 m/s rund 0,2 s und einen Meter Weg lang, der größere Teil davon hinter der Hüfte. Seitdem misst der Test auch die Kniebeugung beim Abdruck (20 Grad).

## 167. „Hampelmann“: Arme im freien Sprintclip schwingen nie nach vorn (19.12.2026, M0 Etappe 2, Nelsons Urteil)
Gemessen im Clip: Oberarm −87 bis −9 Grad, 30 bis 83 Grad abgespreizt, Hüfte dreht 2 Grad. Richtwert Sprinter: −60 bis +45, 10 bis 15, rund 10 Grad. Einzelne Winkel zurechtbiegen reichte nicht, der Armzug wird jetzt ganz gerechnet (`FuehreArme`), im Takt des gegenüberliegenden Beins. Vorher alle Gelenkwinkel über einen Doppelschritt ausgeben lassen, dann sieht man es in einer Tabelle. Alle Tests waren grün, und es sah trotzdem falsch aus: Seitdem misst `SprintForm` die Form.

## 168. Schritt verkürzen kappt den Kniehub (19.12.2026, M0 Etappe 2)
Wer die Fußbahn auf 70 % staucht, staucht auch den Schwung. Das Maß des echten Schritts gehört nur in die Standphase, im Schwung behält das Bein die Weite aus dem Clip.

## 169. Gezeichnete Clips sind schief (19.12.2026, M0 Etappe 2)
Im Sprint stand ein Fuß 10 cm weiter vorn als der andere und kam 3,3 % zu früh. Folge: Auf einem Bein sackte er sichtbar ein. `laufclips_auswerten.py` gleicht beide Seiten an und meldet, wie schief der Clip war.

## 170. Ausdauer nach Taste statt nach Zustand ist ausnutzbar (19.12.2026, M0 Etappe 2)
Wer Umschalt hielt, kam auch im Stehen nie zu Atem. Wer dauernd sprang, lief endlos Höchsttempo, denn in der Luft lud die Puste. Verbrauch und Erholung hängen jetzt an Tempo und Bodenkontakt. Gefunden vom Code-Prüfer durch Nachrechnen, nicht durch Spielen.

## 171. Was kein Test misst, kommt ungeprüft aus dem Clip (19.12.2026, M0 Etappe 2, Nelsons Urteil)
„Als würde er irgendwas halten“: Finger 162 Grad gekrümmt, Daumen 1,5 cm vom Zeigefinger, Handgelenk 17 Grad geknickt. Der freie Clip hat eine Faust wie um einen Stab, und unser Code führte Schulter, Arm und Handgelenk, aber keinen Finger. 23 Tests waren grün. Nach jeder Übertragung alle Knochen durchgehen: Wer führt ihn, der Code oder der Clip? Was der Clip führt, einmal messen. Jetzt führt `FuehreHaende` die Finger, gemessen im Test `Haende`.

## 172. Der schlimmste Wert liegt zwischen den Gangarten (19.12.2026, M0 Etappe 2)
Die Brust drehte im Sprint 63 Grad, beim Laufen 84 und bei zwei Dritteln Stick 72. Die erste Korrektur wuchs nur mit dem Laufgewicht und ließ in der Mischung rechnerisch 26 Grad übrig, mehr als im vollen Lauf. Nelson hatte „zeitweise“ gesagt. Jede Korrektur an gemischten Clips auch bei halbem Stick, beim Antritt und im Sprung messen. Der Code-Prüfer hat es nachgerechnet.

## 173. Beruhigen nimmt Kraft weg (19.12.2026, M0 Etappe 2)
Von 63 auf 15 Grad Brustdrehung war zu viel. Zwei KI-Agenten ohne Vorwissen zogen blind die alte Fassung vor: Rücken „wie ein Brett“, hinterer Unterarm „baumelt wie bei einer Marionette“. Jetzt sind es 24 Grad, der Ellbogen bleibt hinten bei 90 Grad gebeugt, das Schulterblatt schiebt 6 Grad mit. Wie viel Brust richtig ist, ist Geschmack, darum steht es als `BrustDrehen` in der Tabelle. Sagt Nelson „zu viel“, zuerst halbieren und nicht abschalten. Danach blind vergleichen, von hinten und von der Seite.

## 174. Im freien Gehclip dreht die Hüfte verkehrt herum (19.12.2026, M0 Etappe 2)
Sie ging zusammen mit der Brust statt dagegen, gegengleich waren 8 % der Bilder statt über 75. Gefunden hat es erst der neue Brusttest mit dem Fall „Gehen“. Offen: Beim Gehen schwingen die Arme kaum hinter den Körper.

## 175. Ein Mittelwert über beide Hände versteckt einen Fehler auf einer Seite (19.12.2026, M0 Etappe 2)
Eine Hand bei 7, die andere bei 70 Grad ergab 38 und blieb unter der Grenze 40. Dazu eine Grenze von 90 Grad, die ein Winkel nie reißen kann. Je Seite und je Bild den schlimmsten Wert nehmen, und jede Grenze einmal mit der Sabotage vergleichen.
