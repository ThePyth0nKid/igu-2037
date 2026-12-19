"""Kleiner MCP-Client fuer Epics Unreal MCP (Streamable HTTP, nur 127.0.0.1).

Aufruf:
  python mcp_probe.py <port> <tool> [json | @datei.json | -]  [--timeout 110]
Exit: 0 ok, 1 Werkzeugfehler (isError), 2 Protokoll-/Verbindungsfehler.
Bilder landen in <Ordner dieses Skripts>/Saved/Probe/ (absoluter Pfad wird ausgegeben).
"""
import argparse
import base64
import json
import pathlib
import sys
import time
import urllib.error
import urllib.request

sys.stdout.reconfigure(encoding="utf-8")
sys.stderr.reconfigure(encoding="utf-8")

BILD_ORDNER = pathlib.Path(__file__).resolve().parent / "Saved" / "Probe"
ENDUNG = {"image/png": ".png", "image/jpeg": ".jpg", "image/webp": ".webp"}


class McpFehler(Exception):
    pass


def _sse_nachrichten(raw):
    for block in raw.replace("\r\n", "\n").split("\n\n"):
        daten = [z[5:].removeprefix(" ") for z in block.split("\n") if z.startswith("data:")]
        if daten:
            yield json.loads("\n".join(daten))


class Sitzung:
    def __init__(self, port, timeout=110.0):
        self.url = f"http://127.0.0.1:{int(port)}/mcp"
        self.timeout = timeout
        self.sid = None
        self.version = None
        self._id = 0

    def _post(self, body, erwarte_id=None):
        h = {"Accept": "application/json, text/event-stream", "Content-Type": "application/json"}
        if self.sid:
            h["Mcp-Session-Id"] = self.sid
        if self.version:
            h["MCP-Protocol-Version"] = self.version
        req = urllib.request.Request(self.url, data=json.dumps(body).encode(), headers=h, method="POST")
        try:
            with urllib.request.urlopen(req, timeout=self.timeout) as r:
                raw = r.read().decode("utf-8")
                self.sid = r.headers.get("Mcp-Session-Id", self.sid)
                art = r.headers.get_content_type()
        except urllib.error.HTTPError as e:
            raise McpFehler(f"HTTP {e.code}: {e.read().decode('utf-8', 'replace')[:2000]}") from e
        except (urllib.error.URLError, TimeoutError, ConnectionError) as e:
            raise McpFehler(f"keine Verbindung zu {self.url}: {e} (laeuft der Editor mit diesem Port?)") from e
        if erwarte_id is None or not raw.strip():
            return None
        try:
            msgs = list(_sse_nachrichten(raw)) if art == "text/event-stream" else [json.loads(raw)]
        except json.JSONDecodeError as e:
            raise McpFehler(f"Antwort ist kein JSON: {raw[:500]}") from e
        for m in msgs:
            if isinstance(m, dict) and m.get("id") == erwarte_id:
                if "error" in m:
                    raise McpFehler(f"JSON-RPC-Fehler: {json.dumps(m['error'], ensure_ascii=False)}")
                return m.get("result")
        raise McpFehler(f"keine Antwort auf Anfrage {erwarte_id}: {raw[:500]}")

    def anfrage(self, methode, params):
        self._id += 1
        return self._post({"jsonrpc": "2.0", "id": self._id, "method": methode, "params": params}, self._id)

    def __enter__(self):
        res = self.anfrage("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                                          "clientInfo": {"name": "mcp_probe", "version": "2"}})
        self.version = (res or {}).get("protocolVersion")
        self._post({"jsonrpc": "2.0", "method": "notifications/initialized"})
        return self

    def __exit__(self, *exc):
        if self.sid:
            try:
                urllib.request.urlopen(urllib.request.Request(
                    self.url, method="DELETE", headers={"Mcp-Session-Id": self.sid}), timeout=5).close()
            except Exception:
                pass
        return False


def rufe(port, tool, args, timeout=110.0):
    """Ruft ein Werkzeug und gibt das MCP-Ergebnis (dict) zurueck."""
    with Sitzung(port, timeout) as s:
        return s.anfrage("tools/call", {"name": tool, "arguments": args})


def ausgeben(res):
    """Druckt Text, speichert Bilder; gibt den Exit-Code zurueck."""
    inhalt = (res or {}).get("content") or []
    for c in inhalt:
        if c.get("type") == "text":
            print(c["text"])
        elif c.get("type") == "image":
            BILD_ORDNER.mkdir(parents=True, exist_ok=True)
            art = c.get("mimeType", "image/png")
            f = BILD_ORDNER / f"bild_{int(time.time() * 1000)}{ENDUNG.get(art, '.bin')}"
            f.write_bytes(base64.b64decode(c["data"]))
            print("BILD:", f)
        else:
            print("[", c.get("type"), "]")
    if not inhalt:
        print(json.dumps(res, ensure_ascii=False))
    return 1 if (res or {}).get("isError") else 0


def _lies_args(wert):
    if wert is None:
        return {}
    if wert == "-":
        return json.loads(sys.stdin.read())
    if wert.startswith("@"):
        return json.loads(pathlib.Path(wert[1:]).read_text(encoding="utf-8-sig"))
    return json.loads(wert)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("port", type=int)
    ap.add_argument("tool")
    ap.add_argument("args", nargs="?", help="JSON, @datei.json oder - (stdin)")
    ap.add_argument("--timeout", type=float, default=110.0)
    a = ap.parse_args()
    try:
        args = _lies_args(a.args)
        sys.exit(ausgeben(rufe(a.port, a.tool, args, a.timeout)))
    except (McpFehler, json.JSONDecodeError, OSError) as e:
        print("FEHLER:", e, file=sys.stderr)
        sys.exit(2)


if __name__ == "__main__":
    main()
