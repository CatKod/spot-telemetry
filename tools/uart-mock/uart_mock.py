#!/usr/bin/env python3
"""UART Mock — gia lap 4-MCU NDJSON 115200 bps khi khong co phan cung.

Muc dich: chay nghiem thu contract `contracts/uart-protocol/` ma khong can board
that. Script nay:

1. Mo phong 4 "thiet bi ao" (H7, S3, CAM, P4).
2. Chay mot "kich ban" (scenario) mo ta luong su kien cong.
3. Validate moi frame theo JSON Schema tu `contracts/uart-protocol/`, dung theo
   HUONG gui (from -> to).

Vi du:
    python tools/uart-mock/uart_mock.py --pair h7-s3 --scenario normal
    python tools/uart-mock/uart_mock.py --pair s3-cam --scenario camera_timeout
    python tools/uart-mock/uart_mock.py --all-pairs --scenario mismatch

Khong co thu vien `jsonschema` thi van chay duoc, chi bo qua validation.
"""

from __future__ import annotations

import argparse
import json
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parents[2]
CONTRACT_DIR = REPO_ROOT / "contracts" / "uart-protocol"

# Schema cho tung HUONG gui (from -> to).
SCHEMA_BY_DIRECTION = {
    ("h7", "s3"): "h7-to-s3.schema.json",
    ("s3", "h7"): "s3-to-h7.schema.json",
    ("s3", "cam"): "s3-cam.schema.json",
    ("cam", "s3"): "s3-cam.schema.json",
    ("s3", "p4"): "s3-p4.schema.json",
    ("p4", "s3"): "s3-p4.schema.json",
}

# Cap UART thuoc 1 "link" vat ly.
PAIR_LINKS = {
    "h7-s3": (("h7", "s3"), ("s3", "h7")),
    "s3-cam": (("s3", "cam"), ("cam", "s3")),
    "s3-p4": (("s3", "p4"), ("p4", "s3")),
}


def pair_key_of(direction: tuple[str, str]) -> str:
    """Ten cap cua mot huong gui, khop voi key cua `PAIR_LINKS`.

    Truoc day `run_scenario` tu ghep ten bang `"-".join(sorted(direction))`,
    nhung `sorted` cho `cam-s3` / `p4-s3` chu khong phai `s3-cam` / `s3-p4`,
    nen `--pair s3-cam` va `--pair s3-p4` **loc sach moi frame**: script in
    "[OK] tat ca frame hop le schema" ma khong validate mot frame nao. Mot
    PASS rong con te hon mot FAIL, vi no lam nguoi doc tin rang contract da
    duoc kiem tra. Tra ten bang cach tra nguoc tu `PAIR_LINKS`.
    """
    for pair, directions in PAIR_LINKS.items():
        if direction in directions:
            return pair
    return "-".join(direction)


# ---------------------------------------------------------------------------
# Validation
# ---------------------------------------------------------------------------


class Validator:
    """Validate frame NDJSON theo JSON Schema trong `contracts/uart-protocol/`."""

    def __init__(self, enabled: bool = True) -> None:
        self.enabled = enabled
        self._validators: dict[str, Any] = {}
        self.failed = False
        #: So frame da thuc su di qua validator. Dung de bat "PASS rong":
        #: mot lan chay khong validate frame nao thi khong chung minh duoc gi.
        self.checked = 0

        if not enabled:
            return

        try:
            from jsonschema import Draft202012Validator
        except ImportError:
            self.enabled = False
            print("[warn] khong tim thay `jsonschema` — BO QUA validation schema.")
            return

        for filename in {
            "h7-to-s3.schema.json",
            "s3-to-h7.schema.json",
            "s3-cam.schema.json",
            "s3-p4.schema.json",
        }:
            path = CONTRACT_DIR / filename
            if not path.exists():
                self.enabled = False
                print(f"[warn] khong tim thay {path} — BO QUA validation schema.")
                return
            schema = json.loads(path.read_text(encoding="utf-8"))
            self._validators[filename] = Draft202012Validator(schema)

    def validate(self, filename: str | None, frame: dict[str, Any]) -> bool:
        if not self.enabled or filename is None:
            return True
        validator = self._validators.get(filename)
        if validator is None:
            return True
        self.checked += 1
        errors = sorted(validator.iter_errors(frame), key=lambda e: list(e.path))
        if errors:
            self.failed = True
            for err in errors:
                print(f"[FAIL] {filename}: {err.message} (frame={frame})")
            return False
        return True


# ---------------------------------------------------------------------------
# Bus NDJSON gia lap
# ---------------------------------------------------------------------------


@dataclass
class Bus:
    """Kenh truyen NDJSON hai chieu giua hai "thiet bi ao" tren mot link UART."""

    name: str
    validator: Validator = field(default_factory=Validator)
    #: (from, to) -> schema dung khi gui theo huong do.
    links: dict[tuple[str, str], str] = field(default_factory=dict)
    #: (from, to) -> bus nhan.
    peers: dict[tuple[str, str], "Bus"] = field(default_factory=dict)

    def link(self, direction: tuple[str, str], peer: "Bus", schema: str) -> None:
        self.links[direction] = schema
        self.peers[direction] = peer

    def send(self, sender: str, receiver: str, frame: dict[str, Any]) -> None:
        direction = (sender, receiver)
        schema = self.links.get(direction)
        self.validator.validate(schema, frame)
        line = json.dumps(frame, ensure_ascii=False, separators=(",", ":"))
        print(f"[{sender} -> {receiver}] {line}")
        peer = self.peers.get(direction)
        if peer is not None:
            peer.receive(sender, receiver, line)

    def receive(self, sender: str, receiver: str, line: str) -> None:
        try:
            json.loads(line)
        except json.JSONDecodeError:
            print(f"[{receiver} <-] (JSON khong hop le, bo qua) {line}")


# ---------------------------------------------------------------------------
# Kich ban
# ---------------------------------------------------------------------------


@dataclass
class Scenario:
    """Mot kich ban gia lap: danh sach (from, to, frame) theo thu tu."""

    name: str
    description: str
    steps: list[tuple[str, str, dict[str, Any]]]


def mask_of(occupied: list[int]) -> str:
    """Bitstring 10 ky tu, index 0 = o 1, '1' = co xe."""
    return "".join("1" if (i + 1) in occupied else "0" for i in range(10))


def build_scenarios() -> dict[str, Scenario]:
    return {
        "normal": Scenario(
            name="normal",
            description="Xe vao binh thuong: RFID -> S3 yeu cau CAM chup -> OCR -> S3 mo servo.",
            steps=[
                ("h7", "s3", {"type": "heartbeat", "uptime_sec": 3600, "err": None}),
                ("h7", "s3", {"type": "slots", "mask": mask_of([]), "free": 10}),
                ("h7", "s3", {"type": "rfid", "uid": "A1B2C3D4", "dir": "IN"}),
                ("s3", "cam", {"type": "capture", "req_id": "req_001", "flash": False}),
                ("cam", "s3", {"type": "ocr_result", "req_id": "req_001", "plate": "51A12345", "conf": 0.91}),
                ("s3", "h7", {"type": "cmd", "servo": "OPEN", "tft_msg": "XIN CHAO - CHAO BAN",
                             "plate": "51A12345",
                             "tft_color": "GREEN", "hold_ms": 5000, "cmd_id": "cmd_0001"}),
                ("s3", "p4", {"type": "ctx", "free": 9, "occupied": [1], "gate": "OPEN",
                             "ts": int(time.time())}),
                ("p4", "s3", {"type": "tool_req", "tool": "GET_SLOTS", "arg": None, "req_id": "t_001"}),
                ("s3", "p4", {"type": "tool_res", "req_id": "t_001", "ok": True,
                             "data": {"free": 9, "occupied": [1]}}),
                ("h7", "s3", {"type": "heartbeat", "uptime_sec": 3610, "err": None}),
            ],
        ),
        "full": Scenario(
            name="full",
            description="Bai da day 10/10: gate KHONG mo cho xe vao.",
            steps=[
                ("h7", "s3", {"type": "slots", "mask": mask_of(list(range(1, 11))), "free": 0}),
                ("h7", "s3", {"type": "rfid", "uid": "B2C3D4E5", "dir": "IN"}),
                ("s3", "cam", {"type": "capture", "req_id": "req_002", "flash": False}),
                ("cam", "s3", {"type": "ocr_result", "req_id": "req_002", "plate": "51B98765", "conf": 0.88}),
                # S3 KHONG gui `servo: OPEN` — barrier dong.
                ("s3", "h7", {"type": "cmd", "servo": "CLOSE", "tft_msg": "BAI DA DAY",
                             "tft_color": "RED", "cmd_id": "cmd_0002"}),
            ],
        ),
        "mismatch": Scenario(
            name="mismatch",
            description="Bien so OCR lech > 1 ky tu: gate KHONG tu dong mo, can admin.",
            steps=[
                ("h7", "s3", {"type": "rfid", "uid": "A1B2C3D4", "dir": "IN"}),
                ("s3", "cam", {"type": "capture", "req_id": "req_003", "flash": False}),
                ("cam", "s3", {"type": "ocr_result", "req_id": "req_003", "plate": "99Z99999", "conf": 0.72}),
                ("s3", "h7", {"type": "cmd", "servo": "HOLD", "tft_msg": "LECH BIEN SO - CAN ADMIN",
                             "tft_color": "YELLOW", "cmd_id": "cmd_0003"}),
            ],
        ),
        "camera_timeout": Scenario(
            name="camera_timeout",
            description="CAM khong tra loi: fallback ve RFID, plate_verified=false.",
            steps=[
                ("h7", "s3", {"type": "rfid", "uid": "A1B2C3D4", "dir": "IN"}),
                ("s3", "cam", {"type": "capture", "req_id": "req_004", "flash": False}),
                ("cam", "s3", {"type": "ocr_error", "req_id": "req_004",
                              "error": "ocr_timeout", "timeout": True}),
                ("s3", "h7", {"type": "cmd", "servo": "OPEN", "tft_msg": "RFID ONLY - UNVERIFIED",
                             "tft_color": "YELLOW", "hold_ms": 5000, "cmd_id": "cmd_0004"}),
            ],
        ),
        "no_plate": Scenario(
            name="no_plate",
            description="Quet the RFID nhung CAM khong thay bien so: fallback ve RFID.",
            steps=[
                ("h7", "s3", {"type": "rfid", "uid": "A1B2C3D4", "dir": "IN"}),
                ("s3", "cam", {"type": "capture", "req_id": "req_005", "flash": False}),
                ("cam", "s3", {"type": "ocr_error", "req_id": "req_005",
                              "error": "no_plate_detected", "timeout": False}),
                ("s3", "h7", {"type": "cmd", "servo": "OPEN", "tft_msg": "RFID ONLY - UNVERIFIED",
                             "tft_color": "YELLOW", "hold_ms": 5000, "cmd_id": "cmd_0005"}),
            ],
        ),
    }


# ---------------------------------------------------------------------------
# Bus gia lap theo cap
# ---------------------------------------------------------------------------


def build_network(validator: Validator) -> dict[tuple[str, str], Bus]:
    """Tao moi bus theo huong gui, noi chung theo link vat ly."""
    buses: dict[tuple[str, str], Bus] = {}

    for pair, directions in PAIR_LINKS.items():
        for direction in directions:
            buses[direction] = Bus(name=f"{direction[0]}->{direction[1]}", validator=validator)

    for pair, directions in PAIR_LINKS.items():
        for direction in directions:
            reverse = (direction[1], direction[0])
            schema = SCHEMA_BY_DIRECTION[direction]
            buses[direction].link(direction, buses[reverse], schema)

    return buses


def run_scenario(
    scenario: Scenario,
    validator: Validator,
    delay_ms: int,
    pairs: list[str] | None = None,
) -> bool:
    buses = build_network(validator)

    print(f"\n=== Kich ban: {scenario.name} ===")
    print(f"    {scenario.description}\n")

    for sender, receiver, frame in scenario.steps:
        direction = (sender, receiver)
        if direction not in buses:
            continue
        if pairs is not None:
            # Chi chay cac frame thuoc cap duoc chon.
            if pair_key_of(direction) not in pairs:
                continue
        buses[direction].send(sender, receiver, frame)
        if delay_ms > 0:
            time.sleep(delay_ms / 1000.0)

    return not validator.failed


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------


def main(argv: list[str] | None = None) -> int:
    scenarios = build_scenarios()
    parser = argparse.ArgumentParser(
        prog="uart_mock",
        description="Gia lap giao tiep UART NDJSON 4-MCU theo contracts/uart-protocol/.",
    )
    parser.add_argument(
        "--pair",
        choices=sorted(PAIR_LINKS.keys()),
        default="h7-s3",
        help="Cap UART can chay (mac dinh: h7-s3).",
    )
    parser.add_argument(
        "--all-pairs",
        action="store_true",
        help="Chay kich ban tren tat ca 3 cap UART.",
    )
    parser.add_argument(
        "--scenario",
        choices=sorted(scenarios.keys()),
        default="normal",
        help="Kich ban mo ta luong su kien (mac dinh: normal).",
    )
    parser.add_argument(
        "--delay-ms",
        type=int,
        default=0,
        help="Thoi gian nghi giua cac frame (ms). Mac dinh 0 = ghi ngay.",
    )
    parser.add_argument(
        "--no-validate",
        action="store_true",
        help="Bo qua validate JSON Schema.",
    )
    args = parser.parse_args(argv)

    validator = Validator(enabled=not args.no_validate)
    scenario = scenarios[args.scenario]

    pairs = sorted(PAIR_LINKS.keys()) if args.all_pairs else [args.pair]
    ok = run_scenario(scenario, validator, args.delay_ms, pairs)

    print()
    if validator.enabled and validator.failed:
        print("[FAIL] Co frame khong hop le schema.")
        return 1
    if validator.enabled and validator.checked == 0:
        # Khong co frame nao di qua validator = script chua kiem tra gi ca.
        # Day tung la "PASS" khi `--pair s3-cam`/`--pair s3-p4` loc sach moi
        # frame vi ten cap tinh sai (sorted() cho "cam-s3", khong phai "s3-cam").
        print("[FAIL] Khong co frame nao duoc validate — kich ban/cap nay khong kiem tra gi.")
        return 1
    print(f"[OK] Kich ban chay xong: {validator.checked} frame hop le schema.")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
