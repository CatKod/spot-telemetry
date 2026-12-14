#!/usr/bin/env python
"""Gui 1 dong xuong console serial roi doc tra loi co timeout CO DINH.

`serial-read.py` chi DOC. Console cua ESP32-P4 la UART0 (COM4) va nhan lenh
theo dong, nen Flow 4 can mot script vua gui vua doc.

Vi sao khong dung `idf.py monitor`: no giu cong va doi nguoi bam Ctrl+], dung
lai la treo terminal. O day `--seconds` la het, va `finally` luon `close()`.

Dung:
    python tools/serial-chat.py --port COM4 --send "How many free slots?" --seconds 120
"""

from __future__ import annotations

import argparse
import sys
import time


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True)
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--send", required=True, help="Dong se gui (tu them \\r\\n)")
    ap.add_argument("--seconds", type=float, default=90.0)
    ap.add_argument("--settle", type=float, default=1.0,
                    help="Cho truoc khi gui, de doc phan log dang chay")
    ap.add_argument("--out", default=None)
    args = ap.parse_args()

    try:
        import serial  # pyserial
    except ImportError:
        print("THIEU pyserial: pip install pyserial", file=sys.stderr)
        return 2

    ser = None
    captured: list[str] = []
    sent_at = None
    deadline = time.time() + args.seconds
    try:
        ser = serial.Serial(args.port, args.baud, timeout=0.3)
        ser.reset_input_buffer()
        time.sleep(args.settle)
        ser.write((args.send + "\r\n").encode("utf-8"))
        ser.flush()
        sent_at = time.time()
        print(f"[serial-chat] da gui: {args.send!r}", file=sys.stderr)

        while time.time() < deadline:
            chunk = ser.read(4096)
            if not chunk:
                continue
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
        print(f"\n[serial-chat] da ghi -> {args.out}", file=sys.stderr)
    if sent_at is not None:
        print(f"[serial-chat] doc trong {args.seconds:.0f}s", file=sys.stderr)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
