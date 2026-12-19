"""Fuehrt eine .py-Datei im Unreal-Editor aus (execute_python ueber Epics MCP).

Aufruf: python py_run.py <port> <skript.py> [--timeout 110]
Exit wie mcp_probe: 0 ok, 1 Skriptfehler, 2 Verbindung/Protokoll.
"""
import argparse
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import mcp_probe  # noqa: E402

PY_TOOLSET = "editor_toolset.toolsets.python_scripting.PythonScriptingTools"


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("port", type=int)
    ap.add_argument("skript", type=pathlib.Path)
    ap.add_argument("--timeout", type=float, default=110.0)
    a = ap.parse_args()
    try:
        code = a.skript.read_text(encoding="utf-8-sig")
        res = mcp_probe.rufe(a.port, "call_tool", {
            "toolset_name": PY_TOOLSET, "tool_name": "execute_python",
            "arguments": {"script": {"content": code, "language": "Python"}}}, a.timeout)
        sys.exit(mcp_probe.ausgeben(res))
    except (mcp_probe.McpFehler, OSError) as e:
        print("FEHLER:", e, file=sys.stderr)
        sys.exit(2)


if __name__ == "__main__":
    main()
