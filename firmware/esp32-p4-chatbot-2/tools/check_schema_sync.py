"""Verify the firmware's TOOLS_JSON is byte-identical to the training schema.

A model fine-tuned on one schema and prompted with another produces calls that
look plausible and are wrong, and nothing in the build catches it: the header
compiles, the string is valid JSON, and the tool names still resolve. The only
symptom is a lower score on the board than on the desktop.

So this extracts the literal from `main/tools_schema.h`, applies the same
`json.dumps(separators=(",", ":"))` the trainer uses, and compares bytes. It also
re-measures the window from the header rather than the file, because the header
is what the device actually sends.
"""
from __future__ import annotations

import json
import os
import re
import sys

TRAIN_SCHEMA = r"D:\GitHub\cactus\training\smart-parking\data\tools\parking_tools.json"
HEADER = r"D:\GitHub\spot-telemetry\firmware\esp32-p4-chatbot-2\main\tools_schema.h"


def header_json(path: str) -> str:
    """The C string literal from the header, concatenated the way C would."""
    with open(path, encoding="utf-8") as handle:
        source = handle.read()

    match = re.search(r"#define TOOLS_JSON\s+(.*?)\n\n", source, re.S)
    if not match:
        raise SystemExit("no TOOLS_JSON define found")

    body = match.group(1)
    # each line is a C string literal, possibly with a trailing backslash
    parts = re.findall(r'"((?:[^"\\]|\\.)*)"', body)
    joined = "".join(parts)
    # undo C escapes
    return (joined.replace('\\"', '"').replace("\\\\", "\\")
                  .replace("\\n", "\n").replace("\\t", "\t"))


def canon(tools) -> str:
    return json.dumps(tools, separators=(",", ":"), ensure_ascii=False)


def main() -> int:
    with open(TRAIN_SCHEMA, encoding="utf-8") as handle:
        train = json.load(handle)

    raw = header_json(HEADER)
    try:
        firmware = json.loads(raw)
    except json.JSONDecodeError as exc:
        print(f"FAIL  firmware TOOLS_JSON is not valid JSON: {exc}")
        print(f"      first 200 chars: {raw[:200]!r}")
        return 1

    want = canon(train)
    got = canon(firmware)

    print(f"training schema  {len(want)} bytes")
    print(f"firmware schema  {len(got)} bytes")
    print(f"byte-identical   {'yes' if want == got else 'NO'}")

    if want != got:
        for i, (a, b) in enumerate(zip(want, got)):
            if a != b:
                print(f"\nfirst difference at byte {i}:")
                print(f"  training  ...{want[max(0, i - 40):i + 40]!r}")
                print(f"  firmware  ...{got[max(0, i - 40):i + 40]!r}")
                break
        else:
            longer = "training" if len(want) > len(got) else "firmware"
            print(f"\nthe {longer} schema is longer; they agree up to byte "
                  f"{min(len(want), len(got))}")
        print("\nRe-run the fine-tune with the new schema, or fix the header.")
        return 1

    # Names the firmware dispatches on must be the names the model emits.
    names = [tool["name"] for tool in firmware]
    print(f"\ntools            {', '.join(names)}")

    main_c = os.path.join(os.path.dirname(HEADER), "main.c")
    with open(main_c, encoding="utf-8") as handle:
        source = handle.read()

    missing = [n for n in names if f'"{n}"' not in source]
    if missing:
        print(f"FAIL  main.c has no dispatch entry for: {', '.join(missing)}")
        return 1
    print("dispatch         every tool name appears in main.c")

    return 0


if __name__ == "__main__":
    sys.exit(main())
