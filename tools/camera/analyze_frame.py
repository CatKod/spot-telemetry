"""Phan tich dinh luong mot khung hinh webcam de doan trang thai man hinh.

Khong "nhin" anh: do dac cac vung sang/lat cat va do do lech chuan mau de
tra loi cau hoi "man hinh co hien thi noi dung hay khong".

Cach dung:
    python tools/camera/analyze_frame.py --in D:\\Temp\\p4_frame.jpg
    python tools/camera/analyze_frame.py --in ... --tile 8 --top 6
"""

import argparse
import json
import sys

import cv2
import numpy as np


def describe(tag: str, bgr: np.ndarray) -> dict:
    """Thong ke mot vung anh."""
    gray = cv2.cvtColor(bgr, cv2.COLOR_BGR2GRAY)
    hsv = cv2.cvtColor(bgr, cv2.COLOR_BGR2HSV)
    edges = cv2.Canny(gray, 60, 160)
    return {
        "region": tag,
        "size": f"{bgr.shape[1]}x{bgr.shape[0]}",
        "mean_luma": round(float(gray.mean()), 1),
        "std_luma": round(float(gray.std()), 1),
        "mean_sat": round(float(hsv[:, :, 1].mean()), 1),
        "edge_density_pct": round(float((edges > 0).mean()) * 100, 2),
        "p99_luma": int(np.percentile(gray, 99)),
        "p01_luma": int(np.percentile(gray, 1)),
    }


def find_screen_candidates(bgr: np.ndarray, tile: int, top: int) -> list:
    """Chia anh thanh luoi, xep hang o theo do phang (man hinh = vung phang, sang deu)."""
    h, w = bgr.shape[:2]
    th, tw = h // tile, w // tile
    rows = []
    for ty in range(tile):
        for tx in range(tile):
            y0, y1 = ty * th, (ty + 1) * th
            x0, x1 = tx * tw, (tx + 1) * tw
            sub = bgr[y0:y1, x0:x1]
            gray = cv2.cvtColor(sub, cv2.COLOR_BGR2GRAY)
            edges = cv2.Canny(gray, 60, 160)
            mean = float(gray.mean())
            std = float(gray.std())
            colstd = float(sub.reshape(-1, 3).std(axis=0).mean())
            rows.append(
                {
                    "tile": f"r{ty}c{tx}",
                    "x": x0,
                    "y": y0,
                    "w": tw,
                    "h": th,
                    "mean_luma": round(mean, 1),
                    "std_luma": round(std, 1),
                    "col_std": round(colstd, 1),
                    "edge_pct": round(float((edges > 0).mean()) * 100, 2),
                }
            )

    # Man hinh dang hien thi: sang va co noi dung (std/edge vua phai).
    # Man hinh dang tat / den: mean thap.
    # Man hinh trang tron: mean cao, std rat thap.
    def score(r: dict) -> float:
        return r["mean_luma"] + 2.0 * min(r["std_luma"], 60.0) + 3.0 * min(r["edge_pct"], 8.0)

    rows.sort(key=score, reverse=True)
    return rows[:top]


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--in", dest="src", required=True)
    parser.add_argument("--tile", type=int, default=6)
    parser.add_argument("--top", type=int, default=8)
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()

    bgr = cv2.imread(args.src)
    if bgr is None:
        print(f"Khong doc duoc {args.src}", file=sys.stderr)
        return 1

    whole = describe("WHOLE", bgr)
    tiles = find_screen_candidates(bgr, args.tile, args.top)

    if args.json:
        print(json.dumps({"whole": whole, "tiles": tiles}, ensure_ascii=False, indent=2))
        return 0

    print("=== Toan khung ===")
    for k, v in whole.items():
        print(f"  {k:18s} {v}")
    print("\n=== O sang/nhieu chi tiet nhat (ung vien man hinh) ===")
    print(f"  {'tile':6s} {'pos':>12s} {'luma':>6s} {'std':>6s} {'colstd':>7s} {'edge%':>6s}")
    for t in tiles:
        pos = f"({t['x']},{t['y']})"
        print(
            f"  {t['tile']:6s} {pos:>12s} {t['mean_luma']:6.1f} {t['std_luma']:6.1f} "
            f"{t['col_std']:7.1f} {t['edge_pct']:6.2f}"
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
