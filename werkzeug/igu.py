"""Bauen, prüfen und packen für Ultra 2037, ohne offenen Editor.

  python werkzeug/igu.py bauen                  Editor-Fassung übersetzen
  python werkzeug/igu.py test                   bauen, Tests ohne Bild fahren, urteilen
  python werkzeug/igu.py test --sabotage boden  dasselbe mit einem eingebauten Fehler (welche es gibt: test --help)
  python werkzeug/igu.py urteil <Ordner>        einen vorhandenen Bericht neu beurteilen
  python werkzeug/igu.py paket                  fertiges Spiel nach Paket/ bauen
  python werkzeug/igu.py start                  fertiges Spiel starten wie per Doppelklick, Bild machen, mit Escape beenden
  python werkzeug/igu.py probe                  fertiges Spiel messen und beurteilen
  python werkzeug/igu.py clip                   Clip aus dem fertigen Spiel aufnehmen
  python werkzeug/igu.py skript <Datei.py>      Python-Skript in Unreal ausführen, ohne Fenster

Exit: 0 grün, 1 rot, 2 abgebrochen, 3 Sabotage ungültig (es fiel nicht das Richtige auf).
Bei --sabotage ist rot (1) das gewünschte Ergebnis.
Fehlt ein Bericht, ist er alt oder passt das Paket nicht zum Quelltext, ist das Ergebnis rot.
Wer das Repo ohne Figuren hat, hängt --ohne-figuren an.
Engine-Ordner: Umgebungsvariable IGU_UE, sonst die üblichen Orte. Für Bilder und Clips wird ffmpeg gebraucht.
"""
import argparse
import ctypes
import hashlib
import json
import os
import pathlib
import re
import shutil
import statistics
import subprocess
import sys
import time
from ctypes import wintypes

sys.stdout.reconfigure(encoding="utf-8", line_buffering=True)

WURZEL = pathlib.Path(__file__).resolve().parent.parent
PROJEKT = WURZEL / "IgoultraUniversum.uproject"
ABLAGE = WURZEL / "Saved" / "Spieltest"
PAKET = WURZEL / "Paket"
EXE = PAKET / "Windows" / "IgoultraUniversum.exe"
STEMPEL = PAKET / "stempel.json"
TABELLE = pathlib.Path("Content") / "Daten" / "Bewegung.csv"
SHADER_SPARSAM = "-ini:Engine:[DevOptions.Shaders]:PercentageUnusedShaderCompilingThreads=80"
_PLATZ = "-ini:Game:[/Script/IgoultraUniversum.IguPlatz]:"
# Name: (Schalter, Test, der deswegen rot werden muss)
SABOTAGEN = {
    "boden": (_PLATZ + "bBodenTraegt=False", "IGU.Fundament.PlatzTraegt"),
    "kante": (_PLATZ + "KanteMeter=3", "IGU.Fundament.PlatzTraegt"),
    "linien": (_PLATZ + "RasterReichweite=0", "IGU.Fundament.PlatzHatLinien"),
    "figur": ("-ini:Game:[/Script/IgoultraUniversum.IguKoerper]:FigurNetz=/Game/Fehlt/Fehlt.Fehlt -ini:Game:[/Script/IgoultraUniversum.IguKoerper]:StartFigur=Fehlt", "IGU.Fundament.KoerperSteht"),
    "strecke": ("-ini:Game:[/Script/IgoultraUniversum.IguTeststrecke]:bAufgebaut=False", "IGU.Rennen.RampeUndTreppe"),
    "klotz": ("-ini:Game:[/Script/IgoultraUniversum.IguKoerper]:bKlotzZeigen=False", "IGU.Fundament.KlotzOhneNetz"),
    "slalom": ("-ini:Game:[/Script/IgoultraUniversum.IguTeststrecke]:SlalomDicke=4", "IGU.Rennen.Slalom"),
    "tabelle": ("ausgeliefert:SprintTempo=schnell", "IGU.Rennen.Tabelle"),
    # Ein Wort mit = darin ändert einen Wert der Prüftabelle, mit ausgeliefert: davor eine Kopie der Tabelle, die mit dem Spiel kommt.
    "tempo": ("SprintTempo=6,5", "IGU.Rennen.Sprint100m"),
    "gehen": ("GehenTempo=2,0", "IGU.Rennen.DreiTempi"),
    "bremse": ("Bremsen=4", "IGU.Rennen.Auslaufen"),
    "drehen": ("DrehenSprint=60", "IGU.Rennen.Kurve"),
    "kehrt": ("Anfahren=4", "IGU.Rennen.Umdrehen"),
    "sprung": ("Sprunghoehe=0,8", "IGU.Rennen.SprungHoehe"),
    "weite": ("Sprunghoehe=2,2", "IGU.Rennen.Luecke"),
    "gleiten": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:bSchrittAnpassen=False", "IGU.Rennen.Gang"),
    "wippen": ("Wippen=1,0", "IGU.Rennen.Gang"),
    "schritt": ("Schrittlaenge=1,3", "IGU.Rennen.Gang"),
    "lehnen": ("Vorlehnen=28", "IGU.Rennen.Gang"),
    "zwischen": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:bSchrittAnpassen=False", "IGU.Rennen.ZwischenTempi"),
    "anhalten": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:bWeichAnhalten=False", "IGU.Rennen.Anhalten"),
    "stufen": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:bStufenGlaetten=False", "IGU.Rennen.TreppeRuhig"),
    "arme": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:bArmeFuehren=False", "IGU.Rennen.SprintForm"),
    "haende": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:bHaendeFuehren=False", "IGU.Rennen.Haende"),
    "brust": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:bBrustRuhig=False", "IGU.Rennen.BrustRuhig"),
    "brustwert": ("BrustDrehen=60", "IGU.Rennen.BrustRuhig"),
    "training": ("SprintTempoTrainiert=8,0", "IGU.Rennen.Training"),
    "puste": ("PusteTrainiert=4", "IGU.Rennen.Training"),
    "atem": ("PusteErholen=60", "IGU.Rennen.Puste"),
    "tasten": ("-ini:Game:[/Script/IgoultraUniversum.IguKoerper]:bTastenBelegt=False", "IGU.Rennen.Tasten"),
    "aufnahme": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:bAufnahme=False", "IGU.Rennen.GangForm"),
    "fersen": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:Fersenhub=0.4", "IGU.Rennen.GangForm"),
    "lampe": ("-ini:Game:[/Script/IgoultraUniversum.IguWaschraum]:LampeWatt=1.1", "IGU.Licht.Waschraum"),
    "rasten": ("-ini:Game:[/Script/IgoultraUniversum.IguWaschraum]:Einrasten=0.2", "IGU.Licht.Waschraum"),
    "kurz": ("-ini:Game:[/Script/IgoultraUniversum.IguWaschraum]:bDrahtSpringtAb=False", "IGU.Licht.Kurzschluss"),
    "hilfen": ("-ini:Game:[/Script/IgoultraUniversum.IguWaschraum]:bHilfen=False", "IGU.Licht.Hilfen"),
    "halten": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:bFuesseHalten=False", "IGU.Rennen.Nachsetzen"),
    "fuesse": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:bFuesseAufBoden=False", "IGU.Rennen.FuesseAufRampe"),
    "kleid": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:bKleidFrei=False", "IGU.Rennen.KleidFrei"),
    "kreuz": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:KreuzDazu=20", "IGU.Rennen.RumpfForm"),
    "kniepol": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:bKnieAusClip=False", "IGU.Rennen.BeinGerade"),
    "fussgier": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:FussGierDazu=25", "IGU.Rennen.BeinGerade"),
    "gesicht": ("-ini:Game:[/Script/IgoultraUniversum.IguLaufBild]:EinwaertsDazu=22", "IGU.Rennen.SprintForm"),
}
PRUEFTABELLE = WURZEL / "werkzeug" / "bewegung_pruefung.csv"
UNGELESEN = re.compile(r"Bewegung\.csv: .*lässt sich nicht lesen|Laufbild unvollständig")
ABSTURZ = re.compile(r"Fatal error|Critical error|Assertion failed|Unhandled Exception|Ensure condition failed", re.I)
FREMDER_PORT = re.compile(r"HttpListener on \S*:8000\b|server on port 8000\b")
GB = 1024 ** 3


class Abbruch(Exception):
    pass


# ---------------------------------------------------------------- Windows

k32 = ctypes.WinDLL("kernel32", use_last_error=True)
u32 = ctypes.WinDLL("user32", use_last_error=True)
g32 = ctypes.WinDLL("gdi32", use_last_error=True)
H = wintypes.HANDLE
for dll, name, zurueck, arten in (
    (k32, "OpenProcess", H, [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]),
    (k32, "CloseHandle", wintypes.BOOL, [H]),
    (k32, "TerminateProcess", wintypes.BOOL, [H, wintypes.UINT]),
    (k32, "CreateToolhelp32Snapshot", H, [wintypes.DWORD, wintypes.DWORD]),
    (k32, "GetProcessTimes", wintypes.BOOL, [H] + [ctypes.POINTER(wintypes.FILETIME)] * 4),
    (u32, "GetWindowThreadProcessId", wintypes.DWORD, [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]),
    (u32, "GetClientRect", wintypes.BOOL, [wintypes.HWND, ctypes.POINTER(wintypes.RECT)]),
    (u32, "IsWindowVisible", wintypes.BOOL, [wintypes.HWND]),
    (u32, "GetDC", H, [wintypes.HWND]),
    (u32, "ReleaseDC", ctypes.c_int, [wintypes.HWND, H]),
    (u32, "PrintWindow", wintypes.BOOL, [wintypes.HWND, H, wintypes.UINT]),
    (u32, "PostMessageW", wintypes.BOOL, [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]),
    (g32, "CreateCompatibleDC", H, [H]),
    (g32, "CreateCompatibleBitmap", H, [H, ctypes.c_int, ctypes.c_int]),
    (g32, "SelectObject", H, [H, H]),
    (g32, "DeleteObject", wintypes.BOOL, [H]),
    (g32, "DeleteDC", wintypes.BOOL, [H]),
    (g32, "GetDIBits", ctypes.c_int, [H, H, wintypes.UINT, wintypes.UINT, ctypes.c_void_p, ctypes.c_void_p, wintypes.UINT]),
):
    f = getattr(dll, name)
    f.restype, f.argtypes = zurueck, arten


class _Speicher(ctypes.Structure):
    _fields_ = [("laenge", ctypes.c_ulong), ("last", ctypes.c_ulong)] + [
        (n, ctypes.c_ulonglong) for n in ("ram", "ram_frei", "zusage", "zusage_frei", "virt", "virt_frei", "ext")]


class _Prozess(ctypes.Structure):
    _fields_ = [("dwSize", wintypes.DWORD), ("cntUsage", wintypes.DWORD), ("pid", wintypes.DWORD), ("heap", ctypes.c_void_p),
                ("modul", wintypes.DWORD), ("threads", wintypes.DWORD), ("eltern", wintypes.DWORD), ("prio", wintypes.LONG),
                ("flags", wintypes.DWORD), ("name", wintypes.WCHAR * 260)]


k32.Process32FirstW.argtypes = k32.Process32NextW.argtypes = [H, ctypes.POINTER(_Prozess)]


def speicher():
    """Freier Arbeitsspeicher und freie Zusage in GB."""
    s = _Speicher()
    s.laenge = ctypes.sizeof(s)
    if not k32.GlobalMemoryStatusEx(ctypes.byref(s)):
        raise Abbruch("Speicher nicht messbar")
    return s.ram_frei / GB, s.zusage_frei / GB


def startzeit(pid):
    h = k32.OpenProcess(0x1000, False, pid)
    if not h:
        return None
    zeiten = [wintypes.FILETIME() for _ in range(4)]
    ok = k32.GetProcessTimes(h, *map(ctypes.byref, zeiten))
    k32.CloseHandle(h)
    return (zeiten[0].dwHighDateTime << 32) + zeiten[0].dwLowDateTime if ok else None


def prozessbaum(pid):
    """Alle Nachfahren eines Prozesses als {pid: name}. Ältere Prozesse zählen nicht, denn Windows vergibt Nummern neu."""
    alle, e = {}, _Prozess()
    e.dwSize = ctypes.sizeof(e)
    bild = k32.CreateToolhelp32Snapshot(2, 0)
    weiter = k32.Process32FirstW(bild, ctypes.byref(e))
    while weiter:
        alle[e.pid] = (e.eltern, e.name)
        weiter = k32.Process32NextW(bild, ctypes.byref(e))
    k32.CloseHandle(bild)
    baum, offen = {}, [pid]
    while offen:
        p = offen.pop()
        seit = startzeit(p)
        if p in baum or p not in alle or seit is None:
            continue
        baum[p] = alle[p][1]
        offen += [k for k, (eltern, _) in alle.items() if eltern == p and k != p and (startzeit(k) or 0) >= seit]
    return baum


def beende_baum(pid):
    """Beendet den eigenen Prozessbaum. Den Zen-Server nicht, den teilt sich jeder Unreal-Editor auf dem Rechner."""
    for _ in range(3):
        baum = {p: n for p, n in prozessbaum(pid).items() if n.lower() != "zenserver.exe"}
        if not baum:
            return
        for p in baum:
            h = k32.OpenProcess(1, False, p)
            if h:
                k32.TerminateProcess(h, 1)
                k32.CloseHandle(h)
        time.sleep(0.5)


def spielfenster(pid):
    baum, gefunden = prozessbaum(pid), []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def schau(hwnd, _):
        p, r = wintypes.DWORD(), wintypes.RECT()
        u32.GetWindowThreadProcessId(hwnd, ctypes.byref(p))
        if p.value in baum and u32.IsWindowVisible(hwnd) and u32.GetClientRect(hwnd, ctypes.byref(r)) and r.right > 600:
            gefunden.append((r.right * r.bottom, hwnd, r.right, r.bottom))
        return True

    u32.EnumWindows(schau, 0)
    return max(gefunden)[1:] if gefunden else None


def fensterbild(hwnd, b, h, ziel):
    """Bild nur von diesem Fenster, nie vom Bildschirm."""
    dc = u32.GetDC(hwnd)
    mem = g32.CreateCompatibleDC(dc)
    bmp = g32.CreateCompatibleBitmap(dc, b, h)
    alt = g32.SelectObject(mem, bmp)
    ok = u32.PrintWindow(hwnd, mem, 3)  # 1 nur Inhalt, 2 auch Grafikkarten-Inhalt
    kopf = (ctypes.c_uint32 * 10)(40, b, (-h) & 0xFFFFFFFF, 1 | (32 << 16), 0, 0, 0, 0, 0, 0)
    daten = ctypes.create_string_buffer(b * h * 4)
    g32.SelectObject(mem, alt)
    g32.GetDIBits(mem, bmp, 0, h, daten, kopf, 0)
    g32.DeleteObject(bmp)
    g32.DeleteDC(mem)
    u32.ReleaseDC(hwnd, dc)
    if ok:
        subprocess.run([ffmpeg(), "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "bgr0", "-s", f"{b}x{h}", "-i", "-", str(ziel)],
                       input=daten.raw, check=False)
    return bool(ok) and ziel.exists()


# ---------------------------------------------------------------- Helfer

def engine():
    orte = [os.environ.get("IGU_UE"), pathlib.Path.home() / "Epic Games" / "UE_5.9", "C:/Program Files/Epic Games/UE_5.9"]
    for ort in filter(None, orte):
        if (pathlib.Path(ort) / "Engine" / "Build" / "Build.version").exists():
            return pathlib.Path(ort) / "Engine"
    raise Abbruch("Unreal 5.9 nicht gefunden, IGU_UE setzen")


def ffmpeg():
    weg = shutil.which("ffmpeg")
    if not weg:
        raise Abbruch("ffmpeg fehlt")
    return weg


def pruefe_platz(ram, zusage, platte=50.0):
    ram_frei, zusage_frei = speicher()
    platte_frei = shutil.disk_usage(WURZEL).free / GB
    print(f"Frei: RAM {ram_frei:.1f} GB, Zusage {zusage_frei:.1f} GB, Platte {platte_frei:.0f} GB")
    if ram_frei < ram or zusage_frei < zusage or platte_frei < platte:
        raise Abbruch(f"Zu wenig frei. Gebraucht: RAM {ram}, Zusage {zusage}, Platte {platte} GB")


def quellstand():
    """Prüfsumme über alles, woraus das Spiel entsteht."""
    h = hashlib.sha256()
    dateien = [PROJEKT] + [d for o in ("Source", "Config", "Content") for d in (WURZEL / o).rglob("*") if d.is_file()]
    for d in sorted(dateien):
        h.update(d.relative_to(WURZEL).as_posix().encode())
        h.update(hashlib.sha256(d.read_bytes()).digest())
    return h.hexdigest()


def mit_sabotage(befehl, name, ordner):
    """Hängt den Schalter der Sabotage an. Werte der Tabelle landen in einer eigenen Kopie neben dem Bericht."""
    schalter = SABOTAGEN[name][0] if name else ""
    if not schalter or schalter.startswith("-"):
        # Mehrere Schalter stehen mit Leerzeichen getrennt, Pfade darin haben keine.
        return befehl + [f"-IguTabelle={PRUEFTABELLE}"] + schalter.split()
    art, _, zuweisung = schalter.rpartition(":")
    feld, wert = zuweisung.split("=")
    quelle = WURZEL / TABELLE if art else PRUEFTABELLE
    text, zahl = re.subn(rf"(?m)^{feld};[^;]*", f"{feld};{wert}", quelle.read_text(encoding="utf-8"))
    if zahl != 1:
        raise Abbruch(f"{feld} steht {zahl}-mal in {quelle.name}")
    kopie = ordner / ("ausgeliefert.csv" if art else "bewegung.csv")
    kopie.write_text(text, encoding="utf-8")
    return befehl + ([f"-IguTabelle={PRUEFTABELLE}", f"-IguAusgeliefert={kopie}"] if art else [f"-IguTabelle={kopie}"])


def neuer_ordner(art):
    ordner = ABLAGE / (time.strftime("%Y-%m-%d_%H%M%S") + (f"_{art}" if art else ""))
    ordner.mkdir(parents=True)
    return ordner


def starte(befehl, log, frist, fertig=None, waehrend=None):
    """Startet einen Prozess, überwacht Speicher und Frist. Gibt den Exit-Code zurück, None heißt: hing beim Beenden."""
    log.parent.mkdir(parents=True, exist_ok=True)
    beginn, eng, tief, fertig_seit, hing = time.monotonic(), 0, 99.0, None, False
    with open(log, "wb") as aus:
        p = subprocess.Popen(befehl, stdout=aus, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, cwd=WURZEL)
        try:
            while p.poll() is None:
                time.sleep(0.5)
                ram_frei, zusage_frei = speicher()
                tief = min(tief, ram_frei)
                eng = eng + 1 if ram_frei < 0.8 or zusage_frei < 1.5 else 0
                if eng >= 6:
                    raise Abbruch(f"Speicher zu knapp (RAM {ram_frei:.1f}, Zusage {zusage_frei:.1f} GB), abgebrochen")
                if time.monotonic() - beginn > frist:
                    raise Abbruch(f"Frist von {frist} s überschritten, Log: {log}")
                if waehrend:
                    waehrend(p.pid, time.monotonic() - beginn)
                if fertig and fertig_seit is None and fertig():
                    fertig_seit = time.monotonic()
                if fertig_seit and time.monotonic() - fertig_seit > 30:
                    hing = True
                    break
        finally:
            if p.poll() is None:
                beende_baum(p.pid)
                p.wait(30)
    code = None if hing else p.returncode
    print(f"Dauer {time.monotonic() - beginn:.0f} s, RAM im engsten Moment {tief:.1f} GB frei, "
          + ("hing beim Beenden" if hing else f"Exit {code}"))
    return code


def log_funde(log):
    """Was im Log nie stehen darf."""
    if not log.exists():
        return [f"kein Log: {log.name}"]
    text = log.read_text(encoding="utf-8", errors="replace")
    funde = [f"Absturz oder Fehlerprüfung im Log: {z.strip()[:160]}" for z in text.splitlines() if ABSTURZ.search(z)][:3]
    if UNGELESEN.search(text):
        funde.append("Tabelle oder Laufclips fehlen, das Spiel lief mit Vorgaben")
    if FREMDER_PORT.search(text):
        funde.append("Port 8000 wurde geöffnet, der ist tabu")
    return funde


def melde(pruefungen):
    for name, ok in pruefungen.items():
        print(f"  {'grün' if ok else 'ROT '}  {name}")
    rot = sum(not ok for ok in pruefungen.values())
    print("GRÜN" if not rot else f"ROT: {rot} von {len(pruefungen)}")
    return 1 if rot else 0


def zeige_fehler(log, menge=25):
    text = log.read_text(encoding="utf-8", errors="replace") if log.exists() else ""
    zeilen = [z for z in text.splitlines() if re.search(r"\berror\b|fehler|fatal", z, re.I)]
    print("\n".join((zeilen or text.splitlines()[-menge:])[:menge]))


def bild_ok(bild):
    """Ein schwarzes, weißes oder einfarbiges Bild ist kein Beleg."""
    if not bild.exists():
        return False
    roh = subprocess.run([ffmpeg(), "-v", "error", "-i", str(bild), "-vf", "scale=64:36", "-f", "rawvideo", "-pix_fmt", "gray", "-"],
                         capture_output=True).stdout
    if len(roh) != 64 * 36:
        return False
    mittel, streuung = statistics.fmean(roh), statistics.pstdev(roh)
    print(f"Bild: Helligkeit {mittel:.0f} von 255, Streuung {streuung:.0f}")
    return 30 < mittel < 225 and streuung > 10


def koerper_pruefungen(b, a):
    return {
        "Spielzeit läuft": b.get("spielzeit_s", 0) > 5,
        "Platz ist da": b.get("platz_da") is True,
        "Körper ist da": b.get("koerper_da") is True,
        "Körper steht auf dem Boden": b.get("steht_auf_boden") is True and abs(b.get("fuss_ueber_boden_cm", 999)) <= 3,
        "Sohlen berühren den Boden": abs(b.get("sohle_ueber_boden_cm", 999)) <= 0.5,
        "Körper ist 1,60 bis 2,00 m hoch": 160 <= b.get("koerperhoehe_cm", 0) <= 200,
        "Tabelle wurde gelesen": b.get("tabelle_gelesen") is True,
    } | ({} if a.ohne_figuren else {
        "Alle Laufclips sind da": b.get("laufbild_vollstaendig") is True,
        "Es ist die Figur, kein Klotz": b.get("figur") not in (None, "", "Klotz"),
    })


# ---------------------------------------------------------------- Befehle

def bauen(a):
    pruefe_platz(3.0, 6.0)
    log = WURZEL / "Saved" / "Logs" / "bauen.log"
    code = starte([str(engine() / "Build" / "BatchFiles" / "Build.bat"), "IgoultraUniversumEditor", "Win64", "Development",
                   f"-Project={PROJEKT}", "-WaitMutex", f"-MaxParallelActions={a.parallel}"], log, 1800)
    if code != 0:
        zeige_fehler(log)
    print("BAU GRÜN" if code == 0 else f"BAU ROT, Log: {log}")
    return 0 if code == 0 else 1


def erwartete_tests():
    """Alle Tests, die im Quelltext stehen. Andere Testmakros sind verboten, weil sie hier unbemerkt fehlen könnten."""
    namen, fremd = set(), []
    for datei in (WURZEL / "Source").rglob("*.cpp"):
        text = datei.read_text(encoding="utf-8")
        gut = re.findall(r'IMPLEMENT_SIMPLE_AUTOMATION_TEST\(\s*\w+\s*,\s*"(IGU\.[^"]+)"', text)
        alle = re.findall(r"\b(?:IMPLEMENT_\w*AUTOMATION\w*|(?:BEGIN_)?DEFINE_SPEC)\s*\(", text)
        namen |= set(gut)
        if len(alle) != len(gut):
            fremd.append(datei.name)
    return namen, fremd


def lies_bericht(ordner, seit):
    """Gibt (Zustand je Test, Meldungen je Test, Mängel am Bericht) zurück."""
    datei = pathlib.Path(ordner) / "index.json"
    if not datei.exists():
        return {}, {}, [f"kein Bericht in {ordner}"]
    if datei.stat().st_mtime < seit:
        return {}, {}, ["der Bericht ist zu alt"]
    try:
        kopf = json.loads(datei.read_text(encoding="utf-8-sig"))
        ok, meldungen = {}, {}
        for t in kopf["tests"]:
            fehler = [e["event"]["message"] for e in t.get("entries") or [] if e["event"]["type"] == "Error"]
            ok[t["fullTestPath"]] = t["state"] == "Success" and not fehler and not t.get("errors")
            meldungen[t["fullTestPath"]] = fehler + [e["event"]["message"] for e in t.get("entries") or [] if "IGU-" in e["event"]["message"]]
        maengel = [f"der Kopf des Berichts nennt {kopf[f]} bei „{f}“" for f in ("failed", "notRun") if kopf.get(f) and all(ok.values())]
        return ok, meldungen, maengel
    except (ValueError, KeyError, TypeError, AttributeError) as e:
        return {}, {}, [f"Bericht nicht lesbar ({type(e).__name__}: {e})"]


def urteile(ordner, seit, maengel=(), sabotage=None, nur=None):
    ok, meldungen, mehr = lies_bericht(ordner, seit)
    maengel = list(maengel) + mehr
    erwartet, fremd = erwartete_tests()
    if nur:
        erwartet = {n for n in erwartet if n.startswith(nur)}
    maengel += [f"fremde Testart in {d}, nur IMPLEMENT_SIMPLE_AUTOMATION_TEST mit IGU. ist erlaubt" for d in fremd]
    maengel += ["keine Tests im Quelltext gefunden"] if not erwartet else []
    maengel += [f"{n} fehlt im Bericht" for n in sorted(erwartet - set(ok))]
    for name in sorted(ok):
        print(f"  {'grün' if ok[name] else 'ROT '}  {name}")
        for m in meldungen[name]:
            print(f"          {m}")
    for m in maengel:
        print(f"  ROT   {m}")
    rot = [n for n in ok if not ok[n]]
    if sabotage:
        ziel = SABOTAGEN[sabotage][1]
        if maengel or ziel not in rot:
            print(f"SABOTAGE UNGÜLTIG: {ziel} hätte rot werden müssen, bei vollständigem Bericht")
            return 3
        print(f"ROT wie verlangt: „{sabotage}“ ist in {ziel} aufgefallen")
        return 1
    schlecht = len(rot) + len(maengel)
    print(f"{'GRÜN' if not schlecht else 'ROT'}: {len(ok)} gelaufen, {len(erwartet)} erwartet, {schlecht} rot")
    return 1 if schlecht else 0


def test(a):
    if bauen(a):
        return 1
    if a.sabotage == "alle":
        return alle_sabotagen(a)
    return testlauf(a)


def alle_sabotagen(a):
    """Jeder eingebaute Fehler muss genau in seinem Test auffallen. Nacheinander, weil jeder Lauf gut 2 GB braucht."""
    ergebnis = {}
    for name in SABOTAGEN:
        print(f"--- {name}")
        ergebnis[name] = testlauf(argparse.Namespace(**{**vars(a), "sabotage": name}))
    schlecht = [n for n, code in ergebnis.items() if code != 1]
    print(f"SABOTAGEN {'GRÜN' if not schlecht else 'ROT'}: {len(ergebnis) - len(schlecht)} von {len(ergebnis)} aufgefallen" + (f", nicht: {', '.join(schlecht)}" if schlecht else ""))
    return 1 if schlecht else 0


def testlauf(a):
    pruefe_platz(3.5, 7.0)
    ordner = neuer_ordner(f"sabotage-{a.sabotage}" if a.sabotage else "")
    seit, log = time.time() - 1, ordner / "unreal.log"
    befehl = [str(engine() / "Binaries" / "Win64" / "UnrealEditor-Cmd.exe"), str(PROJEKT), "-game", "-NullRHI", "-unattended",
              "-nopause", "-nosplash", "-nosound", f"-ExecCmds=Automation RunTest {a.nur or 'IGU.'};Quit", f"-ReportExportPath={ordner}",
              f"-abslog={log}", "-benchmark", f"-fps={a.fps}"]  # feste Schritte: schneller als in Echtzeit und jedes Mal gleich
    befehl = mit_sabotage(befehl, a.sabotage, ordner)
    if a.ohne_figuren:
        befehl.append("-IguOhneFiguren")
    if getattr(a, "figur", None):
        befehl.append(f"-IguFigur={a.figur}")
    if os.environ.get("IGU_VERLAUF"):
        befehl.append(f"-IguVerlauf={os.environ['IGU_VERLAUF']}")
    code = starte(befehl, ordner / "ausgabe.txt", 600,
                  lambda: log.exists() and b"TEST COMPLETE. EXIT CODE" in log.read_bytes())
    maengel = log_funde(log)
    if code is None:
        maengel.append("Unreal hing beim Beenden")
    elif code and not a.sabotage and all(lies_bericht(ordner, seit)[0].values()):
        maengel.append(f"Unreal endete mit Exit {code}, obwohl der Bericht grün ist")
    print(f"Bericht: {ordner}")
    if a.nur:
        print("TEILLAUF, zählt nicht als Abnahme")
    return urteile(ordner, seit, maengel, a.sabotage, a.nur)


def pruefe_tabelle(a):
    """Im Paket liegt eine Tabelle, an der man dreht. Packen würde sie überschreiben, darum vorher entscheiden."""
    im_paket, im_projekt = PAKET / "Windows" / "IgoultraUniversum" / TABELLE, WURZEL / TABELLE
    if not im_paket.exists():
        return
    summe = hashlib.sha256(im_paket.read_bytes()).hexdigest()
    # Nach einem gescheiterten Packen fehlt der Stempel. Dann zählt, ob sie von der Tabelle im Projekt abweicht.
    bekannt = json.loads(STEMPEL.read_text(encoding="utf-8")).get("tabelle") if STEMPEL.exists() else None
    if summe == (bekannt or hashlib.sha256(im_projekt.read_bytes()).hexdigest()):
        return
    sicher = WURZEL / "Saved" / "Tabellen" / time.strftime("Bewegung_%Y-%m-%d_%H%M%S.csv")
    sicher.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy(im_paket, sicher)
    print(f"Die Tabelle im Paket wurde geändert. Gesichert als {sicher}")
    if a.tabelle == "uebernehmen":
        shutil.copy(im_paket, im_projekt)
        print("Sie gilt jetzt auch im Projekt.")
    elif a.tabelle != "verwerfen":
        raise Abbruch("Erst entscheiden: --tabelle uebernehmen oder --tabelle verwerfen")


def paket(a):
    if not a.ohne_figuren and not (WURZEL / "Content" / "Figuren").exists():
        raise Abbruch("Die Figuren liegen nicht in diesem Repo. Mit --ohne-figuren packen, dann steht ein Klotz da")
    pruefe_tabelle(a)
    if bauen(a):
        return 1
    pruefe_platz(4.5, 9.0)
    STEMPEL.unlink(missing_ok=True)
    vorher, log = quellstand(), WURZEL / "Saved" / "Logs" / "paket.log"
    # Die Laufclips hängen am Skelett der Figuren. Fehlt es, stürzt Unreal beim Packen der Clips ab.
    kochen = SHADER_SPARSAM + (" -NEVERCOOKDIR=/Game/Bewegung" if a.ohne_figuren else "")
    code = starte([str(engine() / "Build" / "BatchFiles" / "RunUAT.bat"), "BuildCookRun", f"-project={PROJEKT}", "-noP4",
                   "-platform=Win64", "-clientconfig=Development", "-build", "-nocompileeditor", "-cook", "-stage", "-pak",
                   "-archive", f"-archivedirectory={PAKET}", "-unattended", "-utf8output",
                   f"-ubtargs=-MaxParallelActions={a.parallel}", f"-additionalcookeroptions={kochen}"], log, 5400)
    maengel = log_funde(log)
    if code != 0 or not EXE.exists():
        maengel.append("Unreal hat kein Paket gebaut")
        zeige_fehler(log)
    if quellstand() != vorher:
        maengel.append("Während des Packens haben sich Quellen geändert")
    for m in maengel:
        print(f"  ROT   {m}")
    eigene = WURZEL / "Content" / "Privat"
    if not maengel and eigene.exists():
        # Sätze aus der Geschichte liegen nicht im offenen Repo. In unser eigenes Paket gehören sie trotzdem.
        shutil.copytree(eigene, PAKET / "Windows" / "IgoultraUniversum" / "Content" / "Privat", dirs_exist_ok=True)
    if not maengel:
        STEMPEL.write_text(json.dumps({"quellstand": vorher, "tabelle": hashlib.sha256((WURZEL / TABELLE).read_bytes()).hexdigest(), "zeit": time.strftime("%Y-%m-%d %H:%M:%S")}), encoding="utf-8")
    print(f"PAKET GRÜN: {EXE}" if not maengel else f"PAKET ROT, Log: {log}")
    return 1 if maengel else 0


def spiel(a):
    """Das fertige Spiel, mit --roh der Stand aus dem Editor-Bau. Das geht schneller, zählt aber nicht als Beleg fürs Paket."""
    if not a.roh:
        pruefe_paket()
        return [str(EXE)], PAKET / "Windows" / "IgoultraUniversum" / "Saved"
    if bauen(argparse.Namespace(parallel=2)):
        raise Abbruch("Bau ist rot")
    return [str(engine() / "Binaries" / "Win64" / "UnrealEditor.exe"), str(PROJEKT), "-game"], WURZEL / "Saved"


GANGARTEN = ("gehen", "laufen", "sprint")


def runde(a):
    """Schalter für den Autopiloten."""
    return ([f"-IguFigur={a.figur}"] if getattr(a, "figur", None) else []) + strecke(a)


def strecke(a):
    if a.stehen:
        return []
    if getattr(a, "licht", False):
        return ["-IguRunde", "-IguLicht"]
    if getattr(a, "rundum", None):
        return ["-IguRunde", f"-IguRundum={1 + GANGARTEN.index(a.rundum)}", f"-IguDrehen={a.drehen}", f"-IguBlick={a.blick}"]
    return ["-IguRunde"] + (["-IguNurGehen"] if a.gehen else []) + ([f"-IguEtappen={a.etappen}"] if a.etappen else []) + ([f"-IguAb={a.ab}"] if a.ab else []) + ([f"-IguBlick={a.blick}"] if a.blick else [])


def sprint_soll(a):
    """Spitze aus der Tabelle, die das Spiel wirklich liest: normaler Sprint plus das, was das Training bringt."""
    tabelle = (WURZEL if a.roh else PAKET / "Windows" / "IgoultraUniversum") / TABELLE
    wert = {z[0]: float(z[1].replace(",", ".")) for z in (x.split(";") for x in tabelle.read_text(encoding="utf-8-sig").splitlines()[1:]) if len(z) > 1}
    return wert["SprintTempo"] + (wert["SprintTempoTrainiert"] - wert["SprintTempo"]) * wert["Training"] / 100


def gang_soll(a):
    """So schnell muss er in dieser Runde mindestens gewesen sein, aus der Tabelle des Spiels."""
    art = getattr(a, "rundum", None) or ("gehen" if a.gehen else "sprint")
    if art == "sprint":
        return sprint_soll(a) - 0.4
    tabelle = (WURZEL if a.roh else PAKET / "Windows" / "IgoultraUniversum") / TABELLE
    return 0.95 * float(re.search(rf"(?m)^{art.capitalize()}Tempo;([^;]*)", tabelle.read_text(encoding="utf-8-sig"))[1].replace(",", "."))


def runde_pruefungen(b, a):
    if getattr(a, "licht", False):
        return {"Er hat Licht gemacht, 0,2 A auf ein Prozent genau": abs(b.get("licht_ampere", 0) - 0.2) <= 0.002, "Bis zum Ende gespielt": b.get("runde_fertig") is True}
    return {} if a.stehen else {"Runde zu Ende gelaufen": b.get("runde_fertig") is True,
                                "Tempo der Gangart erreicht": b.get("schnellstes_ms", 0) >= gang_soll(a) or bool(a.etappen or a.ab)}


def pruefe_paket():
    if not EXE.exists() or not STEMPEL.exists():
        raise Abbruch("Kein gültiges Paket, erst „paket“ fahren")
    if json.loads(STEMPEL.read_text(encoding="utf-8"))["quellstand"] != quellstand():
        raise Abbruch("Das Paket passt nicht mehr zum Quelltext, erst „paket“ fahren")


def start(a):
    """Startet das Spiel ohne jeden Schalter, also wie per Doppelklick."""
    pruefe_paket()
    pruefe_platz(2.5, 5.0)
    ordner, seit, zustand = neuer_ordner("start"), time.time() - 1, {}

    def schau(pid, alter):
        fenster = spielfenster(pid)
        if fenster and "nach" not in zustand:
            zustand["nach"] = alter
        if fenster and "bild" not in zustand and alter > zustand["nach"] + 12:
            zustand["fenster"] = fenster[1:]
            zustand["bild"] = fensterbild(*fenster, ordner / "start.png")
            for botschaft, rest in ((0x100, 0x00010001), (0x101, 0xC0010001)):  # Escape drücken und loslassen
                u32.PostMessageW(fenster[0], botschaft, 0x1B, rest)
            zustand["escape"] = alter

    code = starte([str(EXE)], ordner / "ausgabe.txt", 120, lambda: "escape" in zustand, schau)
    logs = [x for x in (PAKET / "Windows" / "IgoultraUniversum" / "Saved" / "Logs").glob("*.log") if x.stat().st_mtime >= seit]
    log = max(logs, key=lambda x: x.stat().st_mtime, default=ordner / "fehlt.log")
    if log.exists():
        shutil.copy(log, ordner / "spiel.log")
    text = log.read_text(encoding="utf-8", errors="replace") if log.exists() else ""
    funde = log_funde(log)
    for m in funde:
        print(f"  ROT   {m}")
    print(f"Fenster {zustand.get('fenster')} nach {zustand.get('nach', 0):.1f} s. Belege: {ordner}")
    return melde({
        "Fenster geht auf": "fenster" in zustand,
        "Im Bild ist etwas zu sehen": bool(zustand.get("bild")) and bild_ok(ordner / "start.png"),
        "Die Figur ist geladen": bool(re.search(r"LogIgu: Display: Figur \S+: /Game/", text)) or a.ohne_figuren,
        "Escape beendet das Spiel": "escape" in zustand and code is not None,
        "Sauberes Ende": code == 0 and not funde,
    })


def probe(a):
    vorn, _ = spiel(a)
    pruefe_platz(2.5, 5.0)
    ordner = neuer_ordner("probe" + (f"-sabotage-{a.sabotage}" if a.sabotage else ""))
    datei, seit = ordner / "startprobe.json", time.time() - 1
    befehl = vorn + [f"-IguStartprobe={datei}", f"-ResX={a.breite}", f"-ResY={a.hoehe}", "-windowed", "-unattended",
                     f"-abslog={ordner / 'spiel.log'}"] + runde(a)
    if a.sabotage:
        befehl = mit_sabotage(befehl, a.sabotage, ordner)
    code = starte(befehl, ordner / "ausgabe.txt", 180)
    print(f"Bericht: {ordner}")
    if not datei.exists() or datei.stat().st_mtime < seit:
        print("ROT: keine frische Startprobe")
        return 1
    b = json.loads(datei.read_text(encoding="utf-8"))
    print(json.dumps(b, ensure_ascii=False, indent=2))
    funde = log_funde(ordner / "spiel.log")
    for m in funde:
        print(f"  ROT   {m}")
    if b.get("anlauf_laengstes_bild_ms", 0) > 1000:
        print(f"  ACHTUNG: Beim Anlaufen stand das Spiel {b['anlauf_laengstes_bild_ms'] / 1000:.1f} s")
    return melde(koerper_pruefungen(b, a) | runde_pruefungen(b, a) | {
        "Auflösung wie verlangt": (b.get("breite"), b.get("hoehe")) == (a.breite, a.hoehe),
        "Im Mittel mindestens 60 Bilder je Sekunde": b.get("bilder_je_s_mittel", 0) >= 60,
        "99 von 100 Bildern unter 16,7 ms (60 je Sekunde)": 0 < b.get("bildzeit_p99_ms", 0) <= 16.7,
        "Im Bild ist etwas zu sehen": bild_ok(datei.with_suffix(".png")),
        "Sauberes Ende": code == 0 and not funde,
    })


def clip(a):
    """Lässt das Spiel jedes Bild in festen Schritten speichern. Nimmt nur das Spiel auf, nie den Bildschirm."""
    vorn, ablage = spiel(a)
    ffmpeg()
    pruefe_platz(2.5, 5.0, 60.0)
    ordner, seit = neuer_ordner("clip"), time.time() - 1
    datei = ordner / "startprobe.json"
    code = starte(vorn + [f"-IguStartprobe={datei}", "-IguMessdauer=6", "-benchmark", f"-fps={a.fps}", "-dumpmovie", "-RenderOffscreen", "-traceautostart=0", *runde(a),  # ohne Fenster, stört niemanden
                   f"-ResX={a.breite}", f"-ResY={a.hoehe}", "-windowed", "-unattended", f"-abslog={ordner / 'spiel.log'}"]
                  + (["-dpcvars=r.MotionBlurQuality=0"] if a.scharf else []),
                  ordner / "ausgabe.txt", 900)
    bilder = sorted(x for x in (ablage / "Screenshots").rglob("MovieFrame*")
                    if re.fullmatch(r"MovieFrame\d+", x.stem) and x.stat().st_mtime >= seit)
    b = json.loads(datei.read_text(encoding="utf-8")) if datei.exists() else {}
    ziel, liste = ordner / "clip.mp4", ordner / "bilder.txt"
    alle, menge = bilder, len(bilder)
    if getattr(a, "rundum", None):
        # Anlaufen und das Stehenbleiben nach dem Bericht gehören nicht in den Film. Die Fahrt dauert sechs Sekunden.
        bilder = bilder[-8 * a.fps:-2 * a.fps]
    if bilder:
        liste.write_text("".join(f"file '{x.as_posix()}'\nduration {1 / a.fps:.6f}\n" for x in bilder), encoding="utf-8")
        fehler = subprocess.run([ffmpeg(), "-v", "error", "-y", "-f", "concat", "-safe", "0", "-i", str(liste), "-r", str(a.fps),
                                 "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "20", str(ziel)]).returncode
        if not fehler and ziel.exists():
            for x in alle:
                x.unlink()
    print(f"Clip: {ziel}, {len(bilder)} Bilder")
    return melde(koerper_pruefungen(b, a) | runde_pruefungen(b, a) | {
        "Clip ist lang genug": menge >= 9 * a.fps,
        "Clip ist geschrieben": ziel.exists(),
        "Sauberes Ende": code == 0 and not log_funde(ordner / "spiel.log"),
    })


def skript(a):
    """Führt ein Python-Skript in Unreal aus, ohne Fenster. Zeilen mit „IGU:“ sind die Ausgabe, „IGU: FERTIG“ muss am Ende stehen."""
    pruefe_platz(3.5, 7.0)
    datei = pathlib.Path(a.datei).resolve()
    log = WURZEL / "Saved" / "Logs" / f"skript_{datei.stem}.log"
    log.unlink(missing_ok=True)
    code = starte([str(engine() / "Binaries" / "Win64" / "UnrealEditor-Cmd.exe"), str(PROJEKT), "-run=pythonscript", f"-script={datei}",
                   "-unattended", "-nopause", "-nosplash", "-NullRHI", f"-abslog={log}"], log.with_suffix(".txt"), 1800)
    text = log.read_text(encoding="utf-8", errors="replace") if log.exists() else ""
    for z in text.splitlines():
        if "IGU:" in z or re.search(r"LogPython: Error|Traceback", z):
            print("  " + re.sub(r"^\[.*?\]\[\s*\d+\]", "", z)[:1600])
    funde = log_funde(log)
    for m in funde:
        print(f"  ROT   {m}")
    ok = "IGU: FERTIG" in text and "LogPython: Error" not in text and not funde
    print("SKRIPT GRÜN" if ok else f"SKRIPT ROT (Exit {code}), Log: {log}")
    return 0 if ok else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    unter = ap.add_subparsers(dest="was", required=True)
    for name, tut in (("bauen", bauen), ("test", test), ("paket", paket), ("start", start), ("probe", probe), ("clip", clip)):
        p = unter.add_parser(name)
        p.set_defaults(tut=tut)
        p.add_argument("--ohne-figuren", action="store_true", help="Repo ohne Figuren: der Klotz ist erlaubt")
        if name in ("bauen", "test", "paket"):
            p.add_argument("--parallel", type=int, default=2, help="Übersetzer gleichzeitig")
        if name == "paket":
            p.add_argument("--tabelle", choices=("uebernehmen", "verwerfen"), help="was mit einer geänderten Tabelle im Paket geschieht")
        if name == "test":
            p.add_argument("--nur", help="nur Tests, die so anfangen, zum Beispiel IGU.Rennen.Anhalten")
            p.add_argument("--fps", type=int, default=60, help="Bildrate der Tests, zum Beispiel 30 oder 144")
        if name in ("test", "probe", "clip"):
            p.add_argument("--figur", help="Nummer einer Figur aus WeitereFiguren, sonst die erste")
        if name in ("test", "probe"):
            p.add_argument("--sabotage", choices=[*SABOTAGEN, "alle"] if name == "test" else list(SABOTAGEN), help="Fehler einbauen, muss rot werden. „alle“ prüft jeden einzeln, dann ist 0 gut")
        if name in ("probe", "clip"):
            p.add_argument("--breite", type=int, default=2560 if name == "probe" else 1280)
            p.add_argument("--hoehe", type=int, default=1440 if name == "probe" else 720)
            p.add_argument("--stehen", action="store_true", help="keine Runde laufen, nur Kamera um die Figur")
            p.add_argument("--etappen", type=int, default=0, help="nur die ersten n Etappen der Runde")
            p.add_argument("--ab", type=int, default=0, help="erst mit dieser Etappe anfangen, gezählt ab 0")
            p.add_argument("--gehen", action="store_true", help="statt der Runde langsam gehen, wenden, zurück, stehen bleiben")
            p.add_argument("--rundum", choices=GANGARTEN, help="geradeaus in dieser Gangart, die Kamera fährt in sechs Sekunden einmal um ihn herum")
            p.add_argument("--licht", action="store_true", help="statt der Runde im Waschraum den losen Draht stecken und Licht machen")
            p.add_argument("--drehen", type=int, default=360, help="mit --rundum: so viele Grad fährt die Kamera, 0 bleibt stehen")
            p.add_argument("--fps", type=int, default=30, help="Bilder je Sekunde im Clip")
            p.add_argument("--blick", type=int, default=0, help="Kamera so viele Grad zur Seite, 90 zeigt ihn von der Seite")
            p.add_argument("--roh", action="store_true", help="Editor-Bau statt Paket, nur zum schnellen Ansehen")
            p.add_argument("--scharf", action="store_true", help="ohne Bewegungsunschärfe. Sie verdeckt Fehler an Händen und Füßen")
    p = unter.add_parser("skript")
    p.add_argument("datei")
    p.set_defaults(tut=skript)
    p = unter.add_parser("urteil")
    p.add_argument("ordner")
    p.set_defaults(tut=lambda a: urteile(a.ordner, time.time() - 86400))
    a = ap.parse_args()
    u32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
    try:
        sys.exit(a.tut(a))
    except Abbruch as e:
        print(f"ABBRUCH: {e}")
        sys.exit(2)


if __name__ == "__main__":
    main()
