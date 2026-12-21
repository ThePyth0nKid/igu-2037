"""Misst die Hülle des bekleideten Rumpfes einer Figur aus ihren glTF-Netzen und schreibt Content/Daten/Huelle_<Nummer>.csv.

  python werkzeug/kleiderhuelle.py <Nummer> <Koerper.glb> [<Kleid.glb> ...]

Das Spiel hält Hände und Unterarme außerhalb dieser Hülle (IguLaufBild, „Kleiderabstand“), und der Test IGU.Rennen.KleidFrei prüft es.
Je Höhe eine Zeile: halbe Breite, wie weit der Rumpf nach vorn und nach hinten reicht, und der Knochen, an dem die Scheibe hängt.
Die letzte Zeile „aermel“ nennt in der Spalte Breite den Radius des Unterarms mit Ärmel.
Alles in cm im Netzraum von Unreal: x zur Seite, y nach vorn, z hoch, Sohle auf null. Ärmel, Arme, Hände, Kopf und Kapuze zählen nicht zum Rumpf.
Unterhalb der Hüftgelenke schwingen die Beine. Dort gilt nur die Breite, vorn und hinten stehen auf 40.
Die Figur muss in ihrer Ruhehaltung im glTF stehen, die Arme vom Körper weg.
"""
import json
import pathlib
import struct
import sys

import numpy as np

sys.stdout.reconfigure(encoding="utf-8")
WURZEL = pathlib.Path(__file__).resolve().parent.parent
SCHRITT = 4.0
ARM = ("schulter", "oberarm", "unterarm", "hand", "daumen", "zeige", "mittel", "ring", "klein")
OBEN = ("hals", "kopf", "kapuze", "auge", "kiefer")
BEIN_FREI = 40.0


def glb(pfad):
    """Gelenknamen, Gelenkorte und je Netzteil Punkte, Gelenke und Gewichte. Einheiten wie in der Datei."""
    b = pathlib.Path(pfad).read_bytes()
    n = struct.unpack("<I", b[12:16])[0]
    j = json.loads(b[20:20 + n])
    daten = b[20 + n + 8:]

    def feld(i):
        a = j["accessors"][i]
        bv = j["bufferViews"][a["bufferView"]]
        k = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
        art = np.dtype({5120: "i1", 5121: "u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}[a["componentType"]])
        ab = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
        weit = bv.get("byteStride") or art.itemsize * k
        x = np.stack([np.frombuffer(daten, art, k, ab + i * weit) for i in range(a["count"])]).astype(float)
        return x / {1: 255.0, 2: 65535.0}[art.itemsize] if a.get("normalized") else x

    haut = j["skins"][0]
    namen = [j["nodes"][i]["name"] for i in haut["joints"]]
    orte = np.array([np.linalg.inv(m.reshape(4, 4).T)[:3, 3] for m in feld(haut["inverseBindMatrices"])])
    teile = []
    for m in j["meshes"]:
        for pr in m["primitives"]:
            a = pr["attributes"]
            if "JOINTS_0" in a:
                teile.append((feld(a["POSITION"]), feld(a["JOINTS_0"]).astype(int), feld(a["WEIGHTS_0"])))
    return namen, orte, teile


def ins_netz(namen, orte):
    """glTF (y hoch, Meter) nach Netzraum (z hoch, cm). Die Vorzeichen kommen aus dem Skelett selbst: „R“ liegt bei plus x, die Zehen vor dem Knöchel."""
    o = {k: orte[i] for i, k in enumerate(namen)}
    mass = 100.0 if o["kopf"][1] < 3.0 else 1.0
    sx = 1.0 if o["oberarmR"][0] > o["oberarmL"][0] else -1.0
    sy = 1.0 if o["zehenR"][2] > o["fussR"][2] else -1.0
    return lambda p: np.stack([sx * p[:, 0], sy * p[:, 2], p[:, 1]], -1) * mass


def main():
    nummer, dateien = sys.argv[1], sys.argv[2:]
    rumpf, aermel, gelenke = [], [], None
    for d in dateien:
        namen, orte, teile = glb(d)
        um = ins_netz(namen, orte)
        if gelenke is None:
            gelenke = dict(zip(namen, um(orte)))
        arm = np.array([k.startswith(ARM) for k in namen])
        oben = np.array([k.startswith(OBEN) for k in namen])
        for punkte, gel, gew in teile:
            gew = gew / gew.sum(1, keepdims=True)
            weg = (gew * (arm | oben)[gel]).sum(1)
            rumpf.append(um(punkte)[weg < 0.35])
            # Der Ärmel am Unterarm: Abstand seiner Punkte von der Linie Ellbogen zu Handgelenk.
            for s in "LR":
                unter = np.array([k == "unterarm" + s for k in namen])
                p = um(punkte)[(gew * unter[gel]).sum(1) > 0.6]
                a0, a1 = um(orte[[namen.index("unterarm" + s)]])[0], um(orte[[namen.index("hand" + s)]])[0]
                achse = (a1 - a0) / np.linalg.norm(a1 - a0)
                entlang = (p - a0) @ achse
                p = p[(entlang > 0.25 * np.linalg.norm(a1 - a0)) & (entlang < np.linalg.norm(a1 - a0))]
                if len(p):
                    aermel.append(np.linalg.norm((p - a0) - np.outer((p - a0) @ achse, achse), axis=1))
    rumpf = np.concatenate(rumpf)
    boden = min(gelenke["zehenL"][2], gelenke["zehenR"][2])
    huefte = 0.5 * (gelenke["oberschenkelL"][2] + gelenke["oberschenkelR"][2])
    # Von knapp über dem Knie bis unter die Achsel. Darüber sitzt der Arm selbst am Rumpf.
    unten = 0.5 * (gelenke["unterschenkelL"][2] + gelenke["unterschenkelR"][2]) + 8.0
    oben = 0.5 * (gelenke["oberarmL"][2] + gelenke["oberarmR"][2]) - 10.0
    zeilen = ["Hoehe;Breite;Vorn;Hinten;Knochen"]
    print(f"{nummer}: {len(rumpf)} Punkte am Rumpf, Hüftgelenke {huefte:.1f} cm, Zehen {boden:.1f} cm, Scheiben von {unten:.0f} bis {oben:.0f} cm")
    for z in np.arange(unten, oben + 0.01, SCHRITT):
        p = rumpf[np.abs(rumpf[:, 2] - z) <= SCHRITT / 2]
        if len(p) < 8:
            continue
        knochen = "huefte" if z < gelenke["wirbel"][2] else "wirbel" if z < gelenke["brust"][2] else "brust"
        breite, vorn, hinten = np.abs(p[:, 0]).max(), p[:, 1].max(), p[:, 1].min()
        if z < huefte - 2.0:
            vorn, hinten = BEIN_FREI, -BEIN_FREI
        zeilen.append(f"{z:.1f};{breite:.1f};{vorn:.1f};{hinten:.1f};{knochen}".replace(".", ","))
        print("  " + zeilen[-1])
    radius = float(np.percentile(np.concatenate(aermel), 90)) if aermel else 4.0
    zeilen.append(f"0;{radius:.1f};0;0;aermel".replace(".", ","))
    print(f"  Ärmel am Unterarm: Radius {radius:.1f} cm (90 % der Punkte liegen darin)")
    ziel = WURZEL / "Content" / "Daten" / f"Huelle_{nummer}.csv"
    ziel.write_text("\n".join(zeilen) + "\n", encoding="utf-8")
    print(ziel)


if __name__ == "__main__":
    main()
