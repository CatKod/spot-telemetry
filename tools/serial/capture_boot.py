"""Doc log khoi dong: reset board roi bat ngay tu byte dau.

`probe_ports.py` chi doc nhung gi da qua; firmware boot xong truoc khi ta mo
cong thi log da troi mat. Script nay toggles DTR/RTS de ESP32-P4 reset, roi
doc N giay tu byte dau tien.

Cach dung:
    python tools/serial/capture_boot.py --port COM7 --seconds 15
"""

import argparse
import sys
import time


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", default="COM7")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--seconds", type=float, default=15.0)
    parser.add_argument("--no-reset", action="store_true", help="Khong reset board truoc khi doc")
    args = parser.parse_args()

    try:
        import serial
    except Exception as exc:  # pragma: no cover
        print(f"pyserial khong co: {exc}", file=sys.stderr)
        return 2

    try:
        with serial.Serial(args.port, args.baud, timeout=0.2) as ser:
            if not args.no_reset:
                # DTR -> GPIO0 (boot mode), RTS -> EN (reset). Tren board CH340
                # thuong dung 2 tin hieu nay; giu DTR=false de vao che do boot
                # binh thuong tu flash, chi keo RTS de reset.
                ser.dtr = False
                ser.rts = True
                time.sleep(0.15)
                ser.rts = False
                time.sleep(0.5)
                ser.reset_input_buffer()

            deadline = time.time() + args.seconds
            buf = bytearray()
            while time.time() < deadline:
                chunk = ser.read(1024)
                if chunk:
                    buf += chunk
    except Exception as exc:
        print(f"<khong mo duoc {args.port}: {exc}>", file=sys.stderr)
        return 1

    text = buf.decode("utf-8", errors="replace")
    if not text.strip():
        print("(khong co byte nao sau khi reset)")
        return 0
    sys.stdout.write(text)
    if not text.endswith("\n"):
        sys.stdout.write("\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
