"""Doc nhanh log khoi dong tu cac cong serial de biet board nao dang chay.

Mo tung cong, doc trong N giay, in ra nhung dong co noi dung. Dung pyserial
neu co, khong thi bao ro de nguoi dung biet can cai.

Cach dung:
    python tools/serial/probe_ports.py --ports COM6 COM7 --seconds 6
"""

import argparse
import sys


def try_pyserial():
    try:
        import serial  # noqa: F401
        import serial.tools.list_ports  # noqa: F401
        return True
    except Exception as exc:  # pragma: no cover - phu thuoc moi truong
        print(f"pyserial khong co: {exc}", file=sys.stderr)
        return False


def probe(port: str, seconds: float, baud: int) -> tuple[int, list[str]]:
    import serial

    lines: list[str] = []
    try:
        with serial.Serial(port, baud, timeout=0.3) as ser:
            ser.reset_input_buffer()
            import time

            deadline = time.time() + seconds
            buf = b""
            while time.time() < deadline:
                chunk = ser.read(512)
                if not chunk:
                    continue
                buf += chunk
            text = buf.decode("utf-8", errors="replace")
            lines = [ln.rstrip() for ln in text.splitlines() if ln.strip()]
    except Exception as exc:
        return 1, [f"<khong mo duoc {port}: {exc}>"]
    return 0, lines


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--ports", nargs="+", default=["COM6", "COM7"])
    parser.add_argument("--seconds", type=float, default=6.0)
    parser.add_argument("--baud", type=int, default=115200)
    args = parser.parse_args()

    if not try_pyserial():
        return 2

    for port in args.ports:
        print(f"\n===== {port} @ {args.baud} ({args.seconds}s) =====")
        code, lines = probe(port, args.seconds, args.baud)
        if not lines:
            print("  (khong co byte nao)")
        for ln in lines[-60:]:
            print("  " + ln)
        if code != 0:
            print(f"  exit={code}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
