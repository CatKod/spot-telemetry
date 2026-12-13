"""Analyze real ESP32-CAM B&W printed plate photos vs the online dataset.

Measures luminance, contrast, dynamic range, illumination gradients, sharpness
(Laplacian variance), high-frequency noise, and image dimensions across all
photos in `edge_ai/realcam picture/` and saves a JSON profile to
`edge_ai/real_cam_profile.json` for domain adaptation.
"""

from __future__ import annotations

import glob
import json
import os
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

REPO_ROOT = Path(__file__).resolve().parents[2]
REAL_DIR = REPO_ROOT / "edge_ai" / "realcam picture"
ONLINE_TRAIN_DIR = (
    REPO_ROOT
    / "edge_ai"
    / "dataset"
    / "raw"
    / "wirqhuy-ocr"
    / "lp_ocr_dataset_vi"
    / "imgs"
    / "train"
)
PROFILE_OUT = REPO_ROOT / "edge_ai" / "real_cam_profile.json"


def measure_gray(gray: np.ndarray) -> dict[str, float]:
    h, w = gray.shape
    lap = (
        -4.0 * gray[1:-1, 1:-1]
        + gray[:-2, 1:-1]
        + gray[2:, 1:-1]
        + gray[1:-1, :-2]
        + gray[1:-1, 2:]
    )
    lap_var = float(np.var(lap))

    blur = np.asarray(
        Image.fromarray(gray.astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.0)),
        dtype=np.float32,
    )
    resid = gray - blur
    noise_std = float(np.percentile(np.abs(resid), 50) * 1.4826)

    lr_grad = float(np.mean(gray[:, w // 2 :]) - np.mean(gray[:, : w // 2]))
    tb_grad = float(np.mean(gray[h // 2 :, :]) - np.mean(gray[: h // 2, :]))
    p5, p25, p50, p75, p95 = [
        float(x) for x in np.percentile(gray, [5, 25, 50, 75, 95])
    ]
    return {
        "mean": round(float(np.mean(gray)), 2),
        "std": round(float(np.std(gray)), 2),
        "p5": round(p5, 2),
        "p25": round(p25, 2),
        "p50": round(p50, 2),
        "p75": round(p75, 2),
        "p95": round(p95, 2),
        "dyn_range": round(p95 - p5, 2),
        "lap_var": round(lap_var, 2),
        "noise_std": round(noise_std, 2),
        "lr_grad": round(lr_grad, 2),
        "tb_grad": round(tb_grad, 2),
    }


def summarize(rows: list[dict[str, float]]) -> dict[str, dict[str, float]]:
    keys = [
        "mean",
        "std",
        "p5",
        "p50",
        "p95",
        "dyn_range",
        "lap_var",
        "noise_std",
        "lr_grad",
        "tb_grad",
    ]
    out: dict[str, dict[str, float]] = {}
    for k in keys:
        vals = [r[k] for r in rows]
        out[k] = {
            "min": round(float(np.min(vals)), 2),
            "p25": round(float(np.percentile(vals, 25)), 2),
            "median": round(float(np.median(vals)), 2),
            "mean": round(float(np.mean(vals)), 2),
            "p75": round(float(np.percentile(vals, 75)), 2),
            "max": round(float(np.max(vals)), 2),
        }
    return out


def main() -> None:
    files = sorted(REAL_DIR.glob("*.jpg"))
    print(f"Found {len(files)} real ESP32-CAM photos in {REAL_DIR}")
    real_rows = []
    for f in files:
        im = Image.open(f)
        w, h = im.size
        gray = np.asarray(im.convert("L"), dtype=np.float32)
        # Center plate ROI: x in [15%, 85%], y in [18%, 72%]
        roi = gray[int(h * 0.18) : int(h * 0.72), int(w * 0.15) : int(w * 0.85)]
        m = measure_gray(roi)
        m["file"] = f.name
        m["width"] = w
        m["height"] = h
        m["bytes"] = f.stat().st_size
        real_rows.append(m)
        print(
            f"{f.name:14s} {w}x{h} {m['bytes']:5d}B | "
            f"mean={m['mean']:5.1f} std={m['std']:4.1f} "
            f"[p5={m['p5']:4.1f}, p50={m['p50']:5.1f}, p95={m['p95']:5.1f}] "
            f"dyn={m['dyn_range']:5.1f} | lap={m['lap_var']:5.1f} "
            f"noise={m['noise_std']:4.2f} grad(LR={m['lr_grad']:+5.1f}, TB={m['tb_grad']:+5.1f})"
        )

    normal_rows = [r for r in real_rows if r["p95"] >= 60.0]
    dark_rows = [r for r in real_rows if r["p95"] < 60.0]

    # Sample 200 online dataset images for baseline comparison
    online_files = sorted(ONLINE_TRAIN_DIR.glob("*.jpg"))[::25][:200]
    online_rows = []
    widths, heights = [], []
    for f in online_files:
        im = Image.open(f)
        w, h = im.size
        widths.append(w)
        heights.append(h)
        g = np.asarray(im.convert("L"), dtype=np.float32)
        online_rows.append(measure_gray(g))

    profile = {
        "real_cam_count": len(real_rows),
        "real_cam_normal_count": len(normal_rows),
        "real_cam_dark_outliers": [r["file"] for r in dark_rows],
        "real_cam_all_summary": summarize(real_rows),
        "real_cam_normal_summary": summarize(normal_rows),
        "online_dataset_sample_count": len(online_rows),
        "online_dataset_dims": {
            "width_median": int(np.median(widths)),
            "width_min": int(np.min(widths)),
            "width_max": int(np.max(widths)),
            "height_median": int(np.median(heights)),
            "height_min": int(np.min(heights)),
            "height_max": int(np.max(heights)),
        },
        "online_dataset_summary": summarize(online_rows),
        "per_image": real_rows,
    }
    PROFILE_OUT.write_text(json.dumps(profile, indent=2), encoding="utf-8")
    print(f"\nSaved profile to {PROFILE_OUT}")
    print(f"Dark outliers (p95 < 60, need Flash retry): {profile['real_cam_dark_outliers']}")
    print("\n=== REAL CAM (normal) vs ONLINE DATASET (medians) ===")
    rn = profile["real_cam_normal_summary"]
    on = profile["online_dataset_summary"]
    for k in ["mean", "std", "p5", "p50", "p95", "dyn_range", "lap_var", "noise_std", "lr_grad", "tb_grad"]:
        print(
            f"  {k:10s} | Real: {rn[k]['median']:6.2f} (p25..p75: {rn[k]['p25']:5.1f}..{rn[k]['p75']:5.1f}) "
            f"| Online: {on[k]['median']:6.2f} (p25..p75: {on[k]['p25']:5.1f}..{on[k]['p75']:5.1f})"
        )


if __name__ == "__main__":
    main()
