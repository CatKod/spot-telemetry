# SPDX-License-Identifier: GPL-3.0-only
"""Reset the board and print what it writes to UART0 - the whole client of this
project, and the same port it is flashed over.

Usage:
    python tools/capture.py [seconds]           # default 90
    python tools/capture.py 60 -p COM7 -b 115200

Identical in spirit to the reference project's tools/serial_capture.py, but it
does not import esptool's HardReset (which pins a specific esptool version): it
pulses DTR/RTS the way esptool does, so it works with whatever pyserial the IDF
python env has.
"""
import argparse
import sys
import time

import serial

DEFAULT_PORT = "COM7"
DEFAULT_BAUD = 115200


def hard_reset(port):
    """The classic esptool sequence: DTR controls EN, RTS controls IO0."""
    port.setDTR(False)          # EN high
    port.setRTS(True)           # IO0 low
    time.sleep(0.05)
    port.setDTR(True)           # EN low -> chip in reset
    time.sleep(0.05)
    port.setDTR(False)          # EN high
    port.setRTS(False)          # IO0 high -> boot from flash
    time.sleep(0.05)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("seconds", nargs="?", type=float, default=90.0)
    ap.add_argument("-p", "--port", default=DEFAULT_PORT)
    ap.add_argument("-b", "--baud", type=int, default=DEFAULT_BAUD)
    a = ap.parse_args()

    port = serial.Serial(a.port, a.baud, timeout=0.05)
    port.reset_input_buffer()
    hard_reset(port)
    sys.stderr.write("# capturing %s at %d baud for %.0f s\n" % (a.port, a.baud, a.seconds))

    end = time.time() + a.seconds
    got = 0
    try:
        while time.time() < end:
            chunk = port.read(port.in_waiting or 1)
            if chunk:
                got += len(chunk)
                sys.stdout.write(chunk.decode("utf-8", "replace"))
                sys.stdout.flush()
    except KeyboardInterrupt:
        pass
    finally:
        port.close()
        sys.stderr.write("\n# %d bytes captured\n" % got)


if __name__ == "__main__":
    main()
