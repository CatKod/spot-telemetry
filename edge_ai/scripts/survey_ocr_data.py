"""Survey dataset_adapted manifests and the 20 real ESP32-CAM hold-out photos."""

from __future__ import annotations

import json
from pathlib import Path
from PIL import Image

REPO_ROOT = Path(__file__).resolve().parents[2]
OCR_DIR = REPO_ROOT / "edge_ai" / "dataset_adapted" / "ocr"
REAL_DIR = REPO_ROOT / "edge_ai" / "realcam picture"


def main() -> None:
    print("=== Python ML packages ===")
    for pkg in ("torch", "tensorflow", "onnx", "onnxruntime", "sklearn", "ai_edge_litert", "tflite_runtime"):
        try:
            m = __import__(pkg)
            print(f"  {pkg}: {getattr(m, '__version__', 'OK')}")
        except ImportError:
            print(f"  {pkg}: MISSING")

    print("\n=== OCR manifests (edge_ai/dataset_adapted/ocr/) ===")
    all_chars: set[str] = set()
    for name in ("train.json", "validation.json", "test.json"):
        data = json.loads((OCR_DIR / name).read_text(encoding="utf-8"))
        chars: set[str] = set()
        lens = []
        ratios = []
        for row in data:
            t = row["source_text"]
            chars.update(t)
            all_chars.update(t)
            lens.append(len(t))
            ratios.append(row["width"] / max(row["height"], 1))
        two_line = sum(1 for r in ratios if r < 2.2)
        print(
            f"  {name:16s}: {len(data):4d} imgs | len={min(lens)}..{max(lens)} | "
            f"2-line(W/H<2.2)={two_line:4d} ({two_line*100/len(data):4.1f}%) | "
            f"charset({len(chars)})={''.join(sorted(chars))}"
        )
    print(f"  Combined charset ({len(all_chars)}): {''.join(sorted(all_chars))}")

    print("\n=== 20 Real ESP32-CAM Hold-out Photos ===")
    for p in sorted(REAL_DIR.glob("*.jpg")):
        with Image.open(p) as im:
            w, h = im.size
        gt = p.stem
        unknown = [c for c in gt if c not in all_chars]
        print(f"  {p.name:15s} {w}x{h} | GT={gt:10s} (len={len(gt)}) unknown_chars={unknown}")


if __name__ == "__main__":
    main()
