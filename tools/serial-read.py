#!/usr/bin/env python
"""Doc log serial co timeout CO DINH va LUON dong cong trong `finally`.

Vi sao khong dung `idf.py monitor`: monitor tuong tac giu cong mo va treo
terminal khi khong co ai bam Ctrl+]. Script nay chi DOC, het `--seconds` la
thoat, va `finally` bao dam `ser.close()` chay du tien trinh bi kill mem.

Dung:
    python tools/serial-read.py --port COM3 --seconds 15
    python tools/serial-read.py --port COM4 --seconds 15 --baud 115200 --out log.txt
"""

from __future__ import annotations

import argparse
import sys
import time


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True)
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--seconds", type=float, default=15.0)
    ap.add_argument("--out", default=None, help="Ghi log ra file (UTF-8, thay ky tu loi)")
    args = ap.parse_args()

    try:
        import serial  # pyserial
    except ImportError:
        print("THIEU pyserial: pip install pyserial", file=sys.stderr)
        return 2

    ser = None
    captured: list[str] = []
    deadline = time.time() + args.seconds
    try:
        ser = serial.Serial(args.port, args.baud, timeout=0.3)
        # Khong reset board: ta chi doc cai gi dang chay (hoac vua duoc nap).
        while time.time() < deadline:
            try:
                chunk = ser.read(4096)
            except Exception as exc:  # noqa: BLE001 - USB-serial co the rut giua chung
                print(f"[serial-read] loi doc {args.port}: {exc}", file=sys.stderr)
                break
            if chunk:
                text = chunk.decode("utf-8", errors="replace")
                captured.append(text)
                sys.stdout.write(text)
                sys.stdout.flush()
    finally:
        if ser is not None:
            try:
                ser.close()
            except Exception:  # noqa: BLE001
                pass

    if args.out:
        with open(args.out, "w", encoding="utf-8", errors="replace") as fh:
            fh.write("".join(captured))
        print(f"\n[serial-read] da ghi {len(''.join(captured))} byte -> {args.out}",
              file=sys.stderr)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
