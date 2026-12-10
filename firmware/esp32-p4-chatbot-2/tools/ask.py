# SPDX-License-Identifier: GPL-3.0-only
"""Send one line to the board over UART0 and print everything it answers.

Usage:
    python tools/ask.py "dim the bedroom lights to 55 percent"
    python tools/ask.py --wait 60 "!free"      # a command instead of a prompt

No reset: this talks to the console that is already running, which is the point -
the board's only client is the serial port it is flashed over.
"""
import argparse
import sys
import time

import serial

DEFAULT_PORT = "COM7"
DEFAULT_BAUD = 115200


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("line", help="the text to send, one line")
    ap.add_argument("-p", "--port", default=DEFAULT_PORT)
    ap.add_argument("-b", "--baud", type=int, default=DEFAULT_BAUD)
    ap.add_argument("-w", "--wait", type=float, default=45.0,
                    help="seconds to keep reading after the line is sent")
    a = ap.parse_args()

    port = serial.Serial(a.port, a.baud, timeout=0.05)
    port.write((a.line + "\n").encode("utf-8"))
    sys.stderr.write("# sent: %s\n" % a.line)

    end = time.time() + a.wait
    got = 0
    while time.time() < end:
        chunk = port.read(port.in_waiting or 1)
        if chunk:
            got += len(chunk)
            sys.stdout.write(chunk.decode("utf-8", "replace"))
            sys.stdout.flush()
            # The console prints this after every request; stop as soon as it
            # appears instead of sitting out the whole timeout.
            if b"EVT tokens=" in chunk or b"EVT ERR" in chunk:
                break
    port.close()
    sys.stderr.write("\n# %d bytes\n" % got)


if __name__ == "__main__":
    main()
