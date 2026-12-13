"""Score the desktop engine on the exact set the board was scored on.

The point is comparability: "87% on desktop" was measured on a held-out file
with its own phrasing, so it says nothing about the sentences `board_eval.py`
sends over UART. If the board scores 8/18 on a set the desktop also scores 8/18
on, the gap is the sentences; if the desktop scores 17/18, the gap is the board's
decoder and worth chasing.

Reads the same CASES list from board_eval so the two cannot drift apart.
"""
from __future__ import annotations

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, r"D:\GitHub\cactus\training\smart-parking\tools")

import board_eval  # noqa: E402
from needle import Needle  # noqa: E402

MODEL = r"D:\GitHub\cactus\training\smart-parking\models\parking.cact"
SCHEMA = r"D:\GitHub\cactus\training\smart-parking\data\tools\parking_tools.json"


def main() -> int:
    """One query per process.

    The engine's worker fails on the second `complete()` in the same process
    ("invalid continuation byte" while decoding its own reply), which is why
    `raw_dump.py` takes a single query. Reusing one process here would measure
    that bug instead of the model.
    """
    import json
    import subprocess

    with open(SCHEMA, encoding="utf-8") as handle:
        json.load(handle)

    py = sys.executable
    good = 0
    for query, want_name, want_args in board_eval.CASES:
        code = (
            "import json,sys;"
            "sys.path.insert(0, r'D:\\GitHub\\cactus\\training\\smart-parking\\tools');"
            "from needle import Needle;"
            "tools=open(r'%s',encoding='utf-8').read();"
            "tools=json.dumps(json.loads(tools),separators=(',',':'));"
            "m=Needle(tools=tools,weights=r'%s');"
            "o=m.complete(sys.argv[1],max_new_tokens=256);"
            "print(json.dumps(o.get('function_calls') or []))"
            % (SCHEMA, MODEL)
        )
        proc = subprocess.run([py, "-c", code, query], capture_output=True, text=True)
        line = ""
        for candidate in reversed(proc.stdout.strip().splitlines()):
            if candidate.startswith("["):
                line = candidate
                break
        try:
            calls = json.loads(line) if line else []
        except json.JSONDecodeError:
            calls = []

        if not calls:
            got_name, got_args = None, {}
        else:
            got_name = calls[0].get("name")
            got_args = calls[0].get("arguments") or {}

        ok = got_name == want_name
        if ok and want_args:
            ok = all(str(got_args.get(k)) == str(v) for k, v in want_args.items())
        good += ok
        mark = "ok  " if ok else "MISS"
        detail = "" if ok else f"  want {want_name}{want_args} got {got_name}{got_args}"
        print(f"  {mark} {query:<36}{detail}", flush=True)

    print(f"\ndesktop: {good}/{len(board_eval.CASES)} "
          f"({100.0 * good / len(board_eval.CASES):.1f}%)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
