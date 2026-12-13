"""Score the board itself on a fixed set, in both think modes.

The desktop score (87%) does not transfer automatically: the board decodes
greedily with its own sampler, and the two modes are not equivalent.

With `<think>` allowed the model sometimes reasons its way *out* of a call -
"count_free_slots returns free slots but no tool provides a count" - and answers
with an empty call. With `<think>` forced empty it always calls something, but
loses the disambiguation that reasoning provides, which is how "look up card
3012" became `plate: 3012` instead of `card: 3012`.

Neither mode wins outright, so this measures both on the same sentences and
reports the per-tool breakdown. The winner is the mode with the better total,
not the one that looks smarter on any single case.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sys
import time

CASES = [
    ("how many free slots are there", "count_free_slots", {}),
    ("is the lot full", "count_free_slots", {}),
    ("how many cars are in the lot", "count_free_slots", {}),
    ("free slots", "count_free_slots", {}),
    ("occupied slot list", "count_free_slots", {}),
    ("look up card 3012", "find_car", {"card": 3012}),
    ("card 3012 please", "find_car", {"card": 3012}),
    ("find the car with plate 30H30347", "find_car", {"plate": "30H30347"}),
    ("where is 29YM64527", "find_car", {"plate": "29YM64527"}),
    # Chit-chat: schema v3 dùng `chat_reply(kind)`, enum ĐÓNG 4 giá trị.
    # `kind` chấm chặt - nó là nhãn, không phải văn bản. `text` của câu trả
    # lời do firmware tra bảng, nên không có gì để model sinh sai.
    ("hi", "chat_reply", {"kind": "greet"}),
    ("who are you", "chat_reply", {"kind": "who"}),
    ("what can you do", "chat_reply", {"kind": "help"}),
    ("thanks", "chat_reply", {"kind": "thanks"}),
    # Phải KHÔNG dispatch gì: cổng là việc của S3/H7, không phải P4.
    # Kỳ vọng `ACT none`; nếu model gọi nhầm `find_car` cũng chấp nhận ở mức
    # an toàn (cổng vẫn không mở), nhưng case này chấm chặt để thấy xu hướng.
    ("open the gate", None, {}),
    ("raise the barrier", None, {}),
]


def parse_act(text: str):
    """The last ACT line is the tool the firmware dispatched."""
    last = None
    for line in text.splitlines():
        m = ACT.match(line.strip())
        if m:
            last = m.group(0)[4:].strip()
    return last


def norm_args(raw: str) -> dict:
    out = {}
    for key, value in re.findall(r"(\w+)=(\S+)", raw or ""):
        out[key] = value
    return out


def run(port_name: str, think: int, rows: list[tuple[str, str, dict]]) -> list[tuple]:
    import serial

    port = serial.Serial(port_name, 115200, timeout=0.05)
    buf = b""

    def pump(needle: bytes, limit: float) -> bool:
        nonlocal buf
        start = time.time()
        while time.time() - start < limit:
            data = port.read(65536)
            if data:
                buf += data
            if needle in buf:
                return True
        return False

    pump(b"EVT READY", 30)
    port.write(f"!think {think}\n".encode())
    port.flush()
    time.sleep(0.6)
    buf = b""

    results = []
    for query, want_name, want_args in rows:
        buf = b""
        port.write((query + "\n").encode())
        port.flush()
        time.sleep(0.2)
        pump(b"EVT done", 180)
        text = buf.decode("utf-8", "replace")
        act = parse_act(text) or ""
        if act.startswith("none"):
            got_name, got_args = None, {}
        else:
            parts = act.split(None, 1)
            # Firmware in đúng tên tool trong `ACT`, nên không cần bảng nhãn
            # rút gọn nữa (bảng đó chỉ tồn tại vì gate_barrier in "ACT gate").
            got_name = parts[0]
            got_args = norm_args(parts[1] if len(parts) > 1 else "")

        if want_name is None:
            # Case "phải KHÔNG dispatch gì" (cổng). Không có tool nào là đúng.
            ok = got_name is None
        else:
            ok = got_name == want_name
        if ok and want_args:
            # card prints zero-padded (%04.0f), so compare numerically
            ok = all(str(got_args.get(k, "")).lstrip("0") == str(v).lstrip("0")
                     or got_args.get(k) == str(v)
                     for k, v in want_args.items())
        results.append((query, want_name, want_args, got_name, got_args, ok))

    port.close()
    return results


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("-p", "--port", default="COM14")
    ap.add_argument("--modes", default="0,1")
    args = ap.parse_args()

    modes = [int(m) for m in args.modes.split(",")]
    summary = {}

    for think in modes:
        rows = run(args.port, think, CASES)
        good = sum(1 for r in rows if r[5])
        print(f"\n===== think={think}: {good}/{len(rows)} "
              f"({100.0 * good / len(rows):.1f}%) =====")
        for query, want_name, want_args, got_name, got_args, ok in rows:
            mark = "ok  " if ok else "MISS"
            detail = "" if ok else f"  want {want_name}{want_args} got {got_name}{got_args}"
            print(f"  {mark} {query:<36}{detail}")
        summary[think] = good

    print("\n===== summary =====")
    for think in modes:
        print(f"  think={think}  {summary[think]}/{len(CASES)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
