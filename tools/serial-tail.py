"""Doc log serial tu mot cong COM trong N giay, ghi ra file.

Dung khi can xem board co bootloop / ket noi Wi-Fi that bai hay khong ma
khong muon mo `idf.py monitor` (monitor giu cong va phai Ctrl+] moi thoat).
"""

import sys
import time

import serial


def main() -> int:
    port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    seconds = float(sys.argv[2]) if len(sys.argv) > 2 else 10.0
    baud = int(sys.argv[3]) if len(sys.argv) > 3 else 115200

    deadline = time.time() + seconds
    ser = serial.Serial(port, baud, timeout=0.3)
    ser.setDTR(False)
    ser.setRTS(False)
    while time.time() < deadline:
        line = ser.readline()
        if line:
            sys.stdout.write(line.decode("utf-8", "replace"))
            sys.stdout.flush()
    ser.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
