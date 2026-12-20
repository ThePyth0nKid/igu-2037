"""Rechnet aus Saved/Messung/laufclips.json aus, was das Spiel über jeden Laufclip wissen muss.

Als Standphase zählt: Ballen höchstens 1,5 cm über seinem tiefsten Punkt UND nach hinten unterwegs.
Schreibt Content/Daten/Laufclips.csv: Tempo, bei dem der Fuß nicht rutscht, wann jeder Fuß mitten im Stand ist und wo sein Ballen dann liegt (cm vor dem Nullpunkt)
und wie weit der Rumpf im Mittel nach vorn neigt (Grad).
„L“ und „R“ heißen hier wie im Skelett.
"""
import json
import math
import pathlib
import statistics
import sys

sys.stdout.reconfigure(encoding="utf-8")
WURZEL = pathlib.Path(__file__).resolve().parent.parent
# --grundtakt=Gehen,Laufen: Diese Gangarten nehmen den Takt des Grundkörpers, die übrigen messen selbst. --grundtakt allein: alle.
GRUNDTAKT = next((a.partition("=")[2] or "Gehen,Laufen,Sprint" for a in sys.argv if a.startswith("--grundtakt")), "").split(",")
sys.argv = [a for a in sys.argv if not a.startswith("--grundtakt")]
daten = json.loads((WURZEL / "Saved" / "Messung" / (sys.argv[1] if len(sys.argv) > 1 else "laufclips.json")).read_text(encoding="utf-8"))
LAUF = {"A_Gehen": "Gehen", "A_Laufen": "Laufen", "A_Sprint": "Sprint"}


def stand(p, dt):
    """Indizes, an denen der Ballen am Boden ist, und seine Geschwindigkeit nach hinten in m/s."""
    tief = min(z for _, _, z in p)
    tempo = [(p[i][1] - p[i + 1][1]) / 100 / dt for i in range(len(p) - 1)]
    return [i for i in range(len(tempo)) if max(p[i][2], p[i + 1][2]) <= tief + 1.5 and tempo[i] > 0.2], tempo


def mitte(idx, n):
    """Mitte einer Standphase, auch wenn sie über das Ende der Schleife reicht. Als Anteil 0 bis 1."""
    import cmath
    z = sum(cmath.exp(2j * cmath.pi * (i + 0.5) / n) for i in idx)
    return (cmath.phase(z) / (2 * cmath.pi)) % 1.0


# Eine weitere Figur benutzt dieselben Aufnahmen. Wann ein Fuß mitten im Stand ist, misst sie selbst oder nimmt es vom Grundkörper.
# FG_ARCHITEKT, gemessen am 20.12.2026: Mit dem Takt des Grundkörpers lag sie bis zu 7 % daneben, ihr Sprint-Clip ist kürzer
# geschnitten, und beim Anhalten aus dem Sprint rutschte der Fuß 7,4 cm. Mit eigenem Takt rutschte dafür beim Gehen ein Schritt
# bei 30 Bildern 2,04 cm. Darum: laufclips_auswerten.py laufclips_architekt.json FG-ARCHITEKT --grundtakt=Gehen
TAKT = {}
if len(sys.argv) > 2 and any(GRUNDTAKT):
    for z in (WURZEL / "Content" / "Daten" / "Laufclips.csv").read_text(encoding="utf-8").splitlines()[1:]:
        f = z.replace(",", ".").split(";")
        TAKT[f[1]] = {"L": float(f[3]), "R": float(f[4])}

zeilen = ["Clip;Rolle;TempoMs;StandmitteL;StandmitteR;BallenL;BallenR;Rumpf;SeiteL;SeiteR"]
for name, d in daten.items():
    p, n, dt = d["punkte"], len(d["punkte"]["huefte"]) - 1, d["laenge"] / (len(d["punkte"]["huefte"]) - 1)
    h = [q[2] for q in p["huefte"]]
    zeile = f"{name:<13} {d['laenge']:.3f} s  Becken {min(h):.1f}-{max(h):.1f} cm  Kopf {min(q[2] for q in p['kopf']):.0f}-{max(q[2] for q in p['kopf']):.0f}"
    naht = max(sum((a - b) ** 2 for a, b in zip(p[k][0], p[k][-1])) ** 0.5 for k in p)
    zeile += f"  Naht {naht:.1f} cm"
    schnitt = lambda k, a: statistics.fmean(q[a] for q in p[k][:-1])
    rumpf = math.degrees(math.atan2(schnitt("kopf", 1) - schnitt("huefte", 1), schnitt("kopf", 2) - schnitt("huefte", 2)))
    zeile += f"  Rumpf {rumpf:.1f} Grad"
    if name in ("Idle_Loop", "A_Stehen"):
        zeilen.append(f"IGU_{name};Stehen;0;0;0;0;0;{rumpf:.2f};0;0".replace(".", ","))
    if name in LAUF:
        werte = {}
        for seite in "LR":
            idx, tempo = stand(p["zehen" + seite], dt)
            werte[seite] = (statistics.median(tempo[i] for i in idx), TAKT[LAUF[name]][seite] if LAUF[name] in GRUNDTAKT and TAKT else mitte(idx, n), len(idx) / n,
                            statistics.median(p["zehen" + seite][i][0] for i in idx), min(q[2] for q in p["zehen" + seite]))
            w = werte[seite]
            zeile += f" | {seite}: {w[0]:.2f} m/s, Stand {w[2] * 100:.0f} % um {w[1]:.2f}, x {w[3]:.1f}, tief {w[4]:.1f}"
        ballen = [p["zehen" + s][round(werte[s][1] * n) % n][1] for s in "LR"]
        # Beide Seiten angleichen: genau ein halber Doppelschritt Abstand, gleiche Lage. Gezeichnete Clips sind oft schief.
        schief = (werte["R"][1] - werte["L"][1]) % 1.0 - 0.5
        links = (werte["L"][1] + schief / 2) % 1.0
        mitten, vorn, quer = (links, (links + 0.5) % 1.0), sum(ballen) / 2, (abs(werte["L"][3]) + abs(werte["R"][3])) / 2
        zeile += f" | schief: {schief * 100:.1f} % des Doppelschritts, {ballen[0] - ballen[1]:.1f} cm"
        zeilen.append(f"IGU_{name};{LAUF[name]};{(werte['L'][0] + werte['R'][0]) / 2:.3f};{mitten[0]:.4f};{mitten[1]:.4f};{vorn:.2f};{vorn:.2f};{rumpf:.2f};{-quer:.2f};{quer:.2f}".replace(".", ","))
    print(zeile)
# Zweites Argument: Nummer einer weiteren Figur. Sie bekommt ihre eigene Datei.
ziel = WURZEL / "Content" / "Daten" / (f"Laufclips_{sys.argv[2]}.csv" if len(sys.argv) > 2 else "Laufclips.csv")
ziel.write_text("\n".join(zeilen) + "\n", encoding="utf-8")
print(ziel.read_text(encoding="utf-8"))
