"""Dispatch mot brief markdown sang agy (Antigravity CLI) ma khong bi shell tach.

PowerShell cat brief nhieu dong thanh nhieu argument, nen phai goi truc tiep
qua subprocess voi danh sach argument (khong qua shell).

Cach dung:
    python tools/delegate/dispatch_agy.py --brief .work/brief.md --out .work/agy.out.json [--timeout 2400s]
"""

import argparse
import subprocess
import sys
from pathlib import Path

AGY = Path.home() / "AppData" / "Local" / "agy" / "bin" / "agy.exe"


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--brief", required=True, help="File markdown chua brief")
    parser.add_argument("--out", required=True, help="File JSON ket qua")
    parser.add_argument("--err", default=None, help="File stderr (mac dinh <out>.err)")
    parser.add_argument("--timeout", default="2400s")
    args = parser.parse_args()

    brief_path = Path(args.brief)
    if not brief_path.is_file():
        print(f"Khong thay brief: {brief_path}", file=sys.stderr)
        return 2

    brief = brief_path.read_text(encoding="utf-8")
    if not brief.strip():
        print("Brief rong", file=sys.stderr)
        return 2

    if not AGY.is_file():
        print(f"Khong thay agy: {AGY}", file=sys.stderr)
        return 2

    err_path = Path(args.err) if args.err else Path(args.out + ".err")
    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)

    argv = [
        str(AGY),
        f"--print={brief}",
        "--output-format",
        "json",
        "--print-timeout",
        args.timeout,
    ]

    with open(out_path, "wb") as fo, open(err_path, "wb") as fe:
        proc = subprocess.Popen(argv, stdout=fo, stderr=fe, stdin=subprocess.DEVNULL)

    print(f"pid={proc.pid} out={out_path} err={err_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
