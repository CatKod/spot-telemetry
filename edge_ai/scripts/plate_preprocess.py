"""Stage-1 Plate ROI localization & canonical 128x32 grayscale strip preprocessing.

Designed to be 100% portable to C on ESP32-D0WD-V3 (simple Otsu / box-filter /
gradient projections on 160x120 grayscale, < 10 KB scratch RAM, ~5 ms).
"""

from __future__ import annotations

import numpy as np
from PIL import Image

STRIP_W = 128
STRIP_H = 32
TWO_LINE_ASPECT_THRESHOLD = 2.0


def _otsu_threshold(gray: np.ndarray) -> float:
    hist, _ = np.histogram(gray.ravel(), bins=256, range=(0, 256))
    total = gray.size
    if total == 0:
        return 128.0
    sum_all = float(np.dot(np.arange(256, dtype=np.float64), hist))
    sum_b = 0.0
    w_b = 0.0
    best_var = -1.0
    best_t = 128
    for t in range(256):
        w_b += hist[t]
        if w_b == 0:
            continue
        w_f = total - w_b
        if w_f == 0:
            break
        sum_b += t * hist[t]
        m_b = sum_b / w_b
        m_f = (sum_all - sum_b) / w_f
        var_between = w_b * w_f * (m_b - m_f) ** 2
        if var_between > best_var:
            best_var = var_between
            best_t = t
    return float(best_t)


def _box_blur_2d(img: np.ndarray, rx: int, ry: int) -> np.ndarray:
    """Fast separable 2D box average (trivial O(N) sliding window in C)."""
    # Horizontal pass
    pad_x = np.pad(img, ((0, 0), (rx, rx)), mode="edge")
    cs_x = np.cumsum(pad_x, axis=1, dtype=np.float32)
    cs_x = np.pad(cs_x, ((0, 0), (1, 0)), mode="constant")
    h_avg = (cs_x[:, 2 * rx + 1 :] - cs_x[:, : -(2 * rx + 1)]) / float(2 * rx + 1)
    # Vertical pass
    pad_y = np.pad(h_avg, ((ry, ry), (0, 0)), mode="edge")
    cs_y = np.cumsum(pad_y, axis=0, dtype=np.float32)
    cs_y = np.pad(cs_y, ((1, 0), (0, 0)), mode="constant")
    return (cs_y[2 * ry + 1 :, :] - cs_y[: -(2 * ry + 1), :]) / float(2 * ry + 1)


def detect_plate_roi(full_gray_im: Image.Image) -> tuple[int, int, int, int]:
    """Locate the license plate bounding box (x0, y0, x1, y1) inside a full camera frame.

    Uses column-wise background subtraction (cancels horizontal shadow) combined
    with horizontal character-stroke gradient energy |dx| + separable box blur.
    100% portable to C on ESP32-D0WD-V3 (~5 ms on 160x120 grayscale).
    """
    orig_w, orig_h = full_gray_im.size
    dw, dh = 160, 120
    small = np.asarray(
        full_gray_im.convert("L").resize((dw, dh), Image.Resampling.BILINEAR),
        dtype=np.float32,
    )

    # Ignore bottom 18% (desk/caption) and extreme borders
    y_min, y_max = int(dh * 0.04), int(dh * 0.82)
    x_min, x_max = int(dw * 0.01), int(dw * 0.99)
    roi = small[y_min:y_max, x_min:x_max]
    rh, rw = roi.shape

    # 1. Darkness relative to per-column bright background (cancels LR shadow)
    col_bg = np.percentile(roi, 92, axis=0, keepdims=True)
    darkness = np.clip(col_bg - roi, 0.0, 255.0)
    dark_s = _box_blur_2d(darkness, rx=4, ry=3)

    # 2. Weber-normalized horizontal stroke gradient |dx| / col_bg
    #    (shadow-invariant: dark characters on shadowed right side keep full energy)
    gx = np.abs(np.diff(roi, axis=1, prepend=roi[:, :1])) / np.maximum(col_bg, 25.0)
    gx_s = _box_blur_2d(gx, rx=5, ry=3)

    # Combine normalized darkness + character stroke energy (favor character strokes)
    d_norm = dark_s / max(float(np.percentile(dark_s, 98)), 15.0)
    g_norm = gx_s / max(float(np.percentile(gx_s, 98)), 0.08)
    energy = np.maximum(0.55 * d_norm, g_norm)

    # Row projection: find the main contiguous vertical band
    row_score = np.percentile(energy, 75, axis=1)
    r_thr = max(0.32, float(np.max(row_score)) * 0.45)
    active_rows = np.where(row_score >= r_thr)[0]
    if len(active_rows) < 6:
        return (int(orig_w * 0.10), int(orig_h * 0.14), int(orig_w * 0.90), int(orig_h * 0.78))

    # Pick largest contiguous vertical run (gap tolerance <= 6 rows for 2-line gap)
    best_r0, best_r1 = int(active_rows[0]), int(active_rows[0])
    cur_r0, cur_r1 = best_r0, best_r0
    for r in active_rows[1:]:
        r = int(r)
        if r <= cur_r1 + 6:
            cur_r1 = r
        else:
            if (cur_r1 - cur_r0) > (best_r1 - best_r0):
                best_r0, best_r1 = cur_r0, cur_r1
            cur_r0, cur_r1 = r, r
    if (cur_r1 - cur_r0) > (best_r1 - best_r0):
        best_r0, best_r1 = cur_r0, cur_r1

    # Column projection inside the detected vertical band
    band = energy[best_r0 : best_r1 + 1, :]
    col_score = np.percentile(band, 80, axis=0)
    c_thr = max(0.18, float(np.max(col_score)) * 0.25)
    active_cols = np.where(col_score >= c_thr)[0]
    if len(active_cols) < 12:
        best_c0, best_c1 = int(rw * 0.08), int(rw * 0.92)
    else:
        best_c0, best_c1 = int(active_cols[0]), int(active_cols[0])
        cur_c0, cur_c1 = best_c0, best_c0
        for c in active_cols[1:]:
            c = int(c)
            if c <= cur_c1 + 8:
                cur_c1 = c
            else:
                if (cur_c1 - cur_c0) > (best_c1 - best_c0):
                    best_c0, best_c1 = cur_c0, cur_c1
                cur_c0, cur_c1 = c, c
        if (cur_c1 - cur_c0) > (best_c1 - best_c0):
            best_c0, best_c1 = cur_c0, cur_c1

    # Map back to original resolution with slight padding so border chars aren't clipped
    sx = orig_w / dw
    sy = orig_h / dh
    x0 = max(0, int((x_min + best_c0 - 2) * sx))
    y0 = max(0, int((y_min + best_r0 - 2) * sy))
    x1 = min(orig_w, int((x_min + best_c1 + 3) * sx))
    y1 = min(orig_h, int((y_min + best_r1 + 3) * sy))
    return (x0, y0, x1, y1)


def normalize_contrast(arr: np.ndarray) -> np.ndarray:
    """Robust percentile contrast stretch [p2, p98] -> [0, 255] (C-friendly)."""
    lo = float(np.percentile(arr, 2))
    hi = float(np.percentile(arr, 98))
    span = hi - lo
    if span < 12.0:
        # Almost flat/pitch-black frame (e.g. 30G58236 without flash): avoid amplifying pure noise
        return np.clip((arr - lo) * (255.0 / 64.0), 0.0, 255.0).astype(np.uint8)
    out = (arr - lo) * (255.0 / span)
    return np.clip(out, 0.0, 255.0).astype(np.uint8)


def plate_crop_to_canonical_strip(
    crop_im: Image.Image,
    split_ratio: float = 0.50,
    overlap: float = 0.06,
) -> tuple[np.ndarray, bool]:
    """Convert any 1-line or 2-line plate crop into a canonical 128x32 grayscale uint8 array.

    Returns (strip_u8[32, 128], is_two_line).
    """
    gray = crop_im.convert("L")
    w, h = gray.size
    aspect = w / max(h, 1)

    if aspect < TWO_LINE_ASPECT_THRESHOLD:
        # 2-line Vietnamese plate (e.g. 30F / 465.64 or PC / 32 68):
        # unfold top half + bottom half side-by-side into 128x32
        y_top_end = min(h, max(1, int(round(h * (split_ratio + overlap)))))
        y_bot_start = max(0, min(h - 1, int(round(h * (split_ratio - overlap)))))
        top_part = gray.crop((0, 0, w, y_top_end)).resize(
            (STRIP_W // 2, STRIP_H), Image.Resampling.BILINEAR
        )
        bot_part = gray.crop((0, y_bot_start, w, h)).resize(
            (STRIP_W - STRIP_W // 2, STRIP_H), Image.Resampling.BILINEAR
        )
        strip_im = Image.new("L", (STRIP_W, STRIP_H))
        strip_im.paste(top_part, (0, 0))
        strip_im.paste(bot_part, (STRIP_W // 2, 0))
        arr = np.asarray(strip_im, dtype=np.float32)
        return normalize_contrast(arr), True

    # 1-line Vietnamese plate (e.g. 29A-602.25, 51A-005.30)
    strip_im = gray.resize((STRIP_W, STRIP_H), Image.Resampling.BILINEAR)
    arr = np.asarray(strip_im, dtype=np.float32)
    return normalize_contrast(arr), False


if __name__ == "__main__":
    from pathlib import Path
    from PIL import ImageDraw

    real_dir = Path(__file__).resolve().parents[1] / "realcam picture"
    files = sorted(real_dir.glob("*.jpg"))
    cols, rows = 4, 5
    cw, ch = 180, 56
    canvas = Image.new("RGB", (cols * cw, rows * ch), (20, 20, 20))
    draw = ImageDraw.Draw(canvas)
    for i, f in enumerate(files):
        with Image.open(f) as im:
            box = detect_plate_roi(im)
            crop = im.crop(box)
            strip, is2 = plate_crop_to_canonical_strip(crop)
            x, y = (i % cols) * cw, (i // cols) * ch
            canvas.paste(Image.fromarray(strip, mode="L").convert("RGB"), (x + 26, y + 20))
            tag = f"{f.stem} {'2L' if is2 else '1L'} {box[2]-box[0]}x{box[3]-box[1]}"
            draw.text((x + 4, y + 3), tag, fill=(255, 220, 100))
    out = Path(
        r"C:\Users\kimvi\.gemini\antigravity\brain\47c1238f-a714-4477-83b9-41b1afc4c508\scratch\real20_strips.jpg"
    )
    canvas.save(out, quality=92)
    print("Saved strip preview:", out)
