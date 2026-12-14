#!/usr/bin/env python3
"""
Kich thu servo tren STM32H7 truc tiep qua ST-Link (SWD), khong can quet the RFID.

Dung khi can phan biet "loi firmware" voi "loi phan cung": script nay ghi thang
vao thanh ghi CCR cua TIM3 (PC6) va TIM2 (PA15), bo qua toan bo code C dang chay.
Neu servo van khong quay khi chay script nay thi loi KHONG nam o firmware.

    python tools/servo-sweep.py
    python tools/servo-sweep.py --pulse 1500 --hold 3
    python tools/servo-sweep.py --sweep --step 200 --delay 2

Vi sao can script nay: da co lan servo keu "tach tach" va moi thu o muc thanh ghi
deu dung (PSC/ARR/CCR/GPIO AF deu chuan 50 Hz). Xem
docs/hardware-bringup-checklist.md muc 1.1b.
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

# Dia chi thanh ghi — xem RM0468 (STM32H723) va firmware/stm32h7/Core/Src/tim.c
TIM2_BASE = 0x40000000
TIM3_BASE = 0x40000400
CCR1_OFFSET = 0x34

DEFAULT_CLI = (
    r"D:\ST\STM32CubeCLT_1.22.0\STM32CubeProgrammer\bin\STM32_Programmer_CLI.exe"
)

# Dai quet: phu ca servo 180 do (1000..2000) lan servo 360 do (500..2500).
SWEEP_VALUES = [500, 700, 900, 1100, 1300, 1500, 1700, 1900, 2100, 2300, 2500]


def find_cli() -> str:
    """Tim STM32_Programmer_CLI.exe, uu tien bien moi truong roi den duong dan mac dinh."""
    import os

    env = os.environ.get("STM32_PROGRAMMER_CLI")
    if env and Path(env).is_file():
        return env
    if Path(DEFAULT_CLI).is_file():
        return DEFAULT_CLI
    sys.exit(
        "Khong tim thay STM32_Programmer_CLI.exe.\n"
        "Dat bien moi truong STM32_PROGRAMMER_CLI tro toi file do, vi du:\n"
        '  $env:STM32_PROGRAMMER_CLI = "D:\\ST\\...\\STM32_Programmer_CLI.exe"'
    )


def write_reg(cli: str, address: int, value: int) -> None:
    """Ghi 1 word 32-bit qua SWD o che do hotplug (khong reset MCU)."""
    hex_value = f"0x{value:X}"
    result = subprocess.run(
        [cli, "-c", "port=SWD", "mode=hotplug", "-w32", f"0x{address:X}", hex_value],
        capture_output=True,
        text=True,
    )
    if "complete" not in result.stdout.lower():
        sys.exit(
            f"Ghi that bai tai 0x{address:X} = {hex_value}\n"
            f"stdout: {result.stdout}\nstderr: {result.stderr}"
        )


def read_reg(cli: str, address: int) -> int:
    """Doc 1 word 32-bit, tra ve gia tri so nguyen."""
    result = subprocess.run(
        [cli, "-c", "port=SWD", "mode=hotplug", "-r32", f"0x{address:X}", "1"],
        capture_output=True,
        text=True,
    )
    match = re.search(rf"0x{address:08X}\s*:\s*([0-9A-Fa-f]{{8}})", result.stdout)
    if not match:
        sys.exit(f"Khong doc duoc 0x{address:X}\nstdout: {result.stdout}")
    return int(match.group(1), 16)


def set_pulse(cli: str, pulse_us: int) -> None:
    """Dat cung mot do rong xung ra ca hai kenh (giong servo.c: set_pulse_both)."""
    write_reg(cli, TIM3_BASE + CCR1_OFFSET, pulse_us)
    write_reg(cli, TIM2_BASE + CCR1_OFFSET, pulse_us)


def show_state(cli: str) -> None:
    """In thong so PWM thuc te dang chay — de phat hien timer chua duoc bat."""
    print("Trang thai PWM hien tai:")
    for name, base in (("TIM3 (PC6) ", TIM3_BASE), ("TIM2 (PA15)", TIM2_BASE)):
        cr1 = read_reg(cli, base + 0x00)
        psc = read_reg(cli, base + 0x28)
        arr = read_reg(cli, base + 0x2C)
        ccr = read_reg(cli, base + CCR1_OFFSET)
        running = "dang chay" if cr1 & 1 else "DUNG (CR1.CEN=0)"
        print(
            f"  {name}: CR1=0x{cr1:08X} ({running})  "
            f"PSC={psc}  ARR={arr}  CCR1={ccr} us"
        )
        if arr != 19999:
            print(
                f"    CANH BAO: ARR phai la 19999 (20 ms @ 1 us tick), "
                f"dang la {arr} -> tan so PWM sai."
            )
        if psc != 191:
            print(f"    CANH BAO: PSC phai la 191, dang la {psc}.")


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Kich thu servo STM32H7 qua SWD, khong can quet the RFID.",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=(
            "Vi du:\n"
            "  python tools/servo-sweep.py                    # quet toan dai\n"
            "  python tools/servo-sweep.py --pulse 2000 -t 3  # mo 3 giay roi dong\n"
        ),
    )
    parser.add_argument(
        "--pulse",
        type=int,
        metavar="US",
        help="Dat 1 gia tri xung co dinh (us). Bo qua thi quet toan dai.",
    )
    parser.add_argument(
        "--hold",
        "-t",
        type=float,
        default=2.0,
        metavar="SEC",
        help="So giay giu moi muc xung (mac dinh 2).",
    )
    parser.add_argument(
        "--sweep",
        action="store_true",
        help="Quet toan dai 500..2500 us (mac dinh khi khong co --pulse).",
    )
    parser.add_argument(
        "--delay",
        type=float,
        default=None,
        metavar="SEC",
        help="Alias cua --hold, giu cho de doc.",
    )
    parser.add_argument(
        "--list",
        action="store_true",
        help="Chi in trang thai PWM roi thoat, khong ghi gi.",
    )
    parser.add_argument(
        "--cli",
        default=None,
        metavar="PATH",
        help="Duong dan STM32_Programmer_CLI.exe (mac dinh tu dong do).",
    )
    args = parser.parse_args()

    cli = args.cli or find_cli()
    hold = args.delay if args.delay is not None else args.hold

    print(f"Dung: {cli}")
    show_state(cli)

    if args.list:
        return 0

    if args.pulse is not None:
        if not 500 <= args.pulse <= 2500:
            print(
                f"CANH BAO: {args.pulse} us nam ngoai dai 500..2500 — "
                "servo co the bi ep qua co cua co khi.",
                file=sys.stderr,
            )
        print(f"\nDat xung {args.pulse} us trong {hold} s ...")
        set_pulse(cli, args.pulse)
        import time

        time.sleep(hold)
        return 0

    print(f"\nQuet {len(SWEEP_VALUES)} muc, moi muc giu {hold} s.")
    print("Quan sat servo: quay theo tung vi tri / quay lien tuc / dung yen.\n")
    import time

    try:
        for value in SWEEP_VALUES:
            print(f"  CCR = {value:4d} us", flush=True)
            set_pulse(cli, value)
            time.sleep(hold)
    except KeyboardInterrupt:
        print("\nDa dung giua duong (Ctrl+C).")
        return 130

    # Tra ve vi tri dong that cua thanh chan (700 us — xem servo.h).
    print("\nTra servo ve vi tri DONG (700 us).")
    set_pulse(cli, 700)
    return 0


if __name__ == "__main__":
    sys.exit(main())
