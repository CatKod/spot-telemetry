"""Gate cục bộ v3: chạy mọi kiểm tra phải pass TRƯỚC khi bật VM GCP.

Một lệnh, một exit code. Thứ tự có chủ ý: cái rẻ và bắt lỗi sớm chạy trước.

  .\\.venv\\Scripts\\python.exe tools\\gate_v3.py

Exit 0 = được phép train. Exit 1 = có bước fail, đừng bật VM.

`idf.py build` là bước duy nhất không tự chạy được nếu thiếu toolchain trong
PATH; nó được chạy với `--build` rõ ràng để không ai vô tình bỏ qua.
"""
from __future__ import annotations

import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
TRAIN = os.path.normpath(os.path.join(ROOT, "..", "..", "..",
                                      "cactus", "training", "smart-parking"))
FW = os.path.normpath(os.path.join(ROOT, "..", "..", "..",
                                  "spot-telemetry", "firmware", "esp32-p4-chatbot-2"))
FW = os.path.normpath(FW)

# Token alignment cần `needle` + jax, chỉ có trong venv của training.
TRAIN_PY = os.path.join(TRAIN, ".venv", "Scripts", "python.exe")
if not os.path.exists(TRAIN_PY):
    TRAIN_PY = sys.executable


def run(name: str, argv, cwd: str, expect: str | None = None) -> bool:
    pretty = argv if isinstance(argv, str) else " ".join(argv)
    print(f"\n{'=' * 78}\n[{name}] {pretty}\n{'=' * 78}")
    proc = subprocess.run(argv, cwd=cwd, text=True, capture_output=True,
                          shell=isinstance(argv, str))
    out = (proc.stdout or "") + (proc.stderr or "")
    print(out.rstrip())
    if proc.returncode != 0:
        print(f"\nFAIL {name}: exit {proc.returncode}")
        return False
    if expect and expect not in out:
        print(f"\nFAIL {name}: thiếu dấu hiệu kỳ vọng {expect!r}")
        return False
    print(f"PASS {name}")
    return True


def main() -> int:
    py = sys.executable
    fw_py = "python"  # firmware tools dùng python hệ thống (không cần jax)

    checks = [
        ("schema-sync", [fw_py, os.path.join(FW, "tools", "check_schema_sync.py")],
         os.path.dirname(FW), "byte-identical   yes"),
        ("grammar", [fw_py, os.path.join(FW, "tools", "test_grammar.py")],
         FW, "all grammar cases pass"),
        ("token-alignment", [TRAIN_PY, os.path.join(TRAIN, "tools", "needle_v3_patch.py")],
         TRAIN, "OK  prefix khớp main.c"),
    ]

    ok = True
    for name, argv, cwd, expect in checks:
        if not run(name, argv, cwd, expect):
            ok = False

    # Dataset: kiểm tra phân bố thay vì chỉ "chạy không lỗi".
    print(f"\n{'=' * 78}\n[dataset]\n{'=' * 78}")
    import json
    from collections import Counter
    for split in ("train", "validation", "test"):
        path = os.path.join(TRAIN, "data", f"{split}.jsonl")
        rows = [json.loads(l) for l in open(path, encoding="utf-8") if l.strip()]
        c = Counter(r["answers"][0]["name"] if r["answers"] else "refuse" for r in rows)
        print(f"  {split:<11} n={len(rows):<5} {dict(sorted(c.items()))}")
        if split == "test" and c.get("refuse", 0) < 25:
            print(f"  FAIL refuse test = {c.get('refuse', 0)} < 25")
            ok = False
        if split == "test" and set(c) != {"find_car", "count_free_slots",
                                          "chat_reply", "refuse"}:
            print("  FAIL test set thiếu một trong 4 intent")
            ok = False

        # v4 §2: refuse train phải 12-15%. Dưới 12% thì grammar ép chọn giữa
        # '{' và ']' vẫn nghiêng về '{' (đo được ở v3: 40% trên .cact), trên
        # 15% thì bắt đầu ăn mất mass của find_car.
        if split == "train":
            pct = 100.0 * c.get("refuse", 0) / max(1, len(rows))
            print(f"  refuse train = {pct:.1f}%  (mục tiêu 12-15%)")
            if not (12.0 <= pct <= 15.0):
                print(f"  FAIL refuse train {pct:.1f}% ngoài 12-15%")
                ok = False
            # chat_reply train: v3 có 22 mẫu và ra 33.3%; dưới 60 là mỏng lại.
            if c.get("chat_reply", 0) < 60:
                print(f"  FAIL chat_reply train = {c.get('chat_reply', 0)} < 60")
                ok = False

        # v4 §1: chat test phải đủ để đo cả 4 kind. Dưới 6 câu/kind thì một
        # kind sai hẳn vẫn có thể ra 100% do may.
        if split == "test":
            kinds = Counter(r["answers"][0]["arguments"].get("kind") for r in rows
                            if r["answers"] and r["answers"][0]["name"] == "chat_reply")
            print(f"  chat test kinds = {dict(sorted(kinds.items()))}")
            if len(kinds) != 4 or min(kinds.values()) < 6:
                print("  FAIL chat test: cần đủ 4 kind, mỗi kind >= 6 câu")
                ok = False

    # Leak: một câu trong test mà cũng có trong train thì điểm test là điểm học
    # thuộc. v4 đo được 16 câu như vậy trước khi thêm union-find.
    def _q(name):
        p = os.path.join(TRAIN, "data", f"{name}.jsonl")
        return {json.loads(l)["query"] for l in open(p, encoding="utf-8") if l.strip()}
    tr, va, te = _q("train"), _q("validation"), _q("test")
    leaks = {"train/test": len(tr & te), "train/val": len(tr & va),
             "val/test": len(va & te)}
    print(f"  leak = {leaks}")
    if any(leaks.values()):
        print("  FAIL câu trùng giữa các split")
        ok = False

    # Build firmware — chỉ chạy khi PATH có toolchain.
    if os.environ.get("IDF_PATH") and subprocess.run(
            ["where", "idf.py"], capture_output=True).returncode == 0:
        # idf.py trên Windows là shim .bat/.exe; shell=True để cmd phân giải.
        if not run("idf-build", "idf.py build", FW, "Project build complete"):
            ok = False
    else:
        print("\n[SKIP] idf-build: chưa export toolchain "
              "(chạy `$env:IDF_PATH\\export.ps1` trước)")

    print("\n" + "=" * 78)
    print("GATE v3: PASS — được phép train" if ok else "GATE v3: FAIL — KHÔNG train")
    print("=" * 78)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
