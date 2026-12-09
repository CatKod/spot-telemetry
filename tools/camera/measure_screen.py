"""Do ti le khung hinh cua man hinh trong anh webcam.

Cau hoi can tra loi: man hinh dang gan la 800x1280 (10.1", ti le 0.625) hay
480x640 (2.8", ti le 0.75) hay huong ngang?

Khong "nhin" anh: tim vung sang lon nhat co bien dang chu nhat, roi do ti le
rong/cao cua no. So sanh voi 2 ti le ung vien.

Cach dung:
    python tools/camera/measure_screen.py --in D:\\Temp\\p4_frame.jpg
"""

import argparse
import sys

import cv2
import numpy as np


def largest_bright_rect(bgr: np.ndarray, thresh: int) -> tuple:
    gray = cv2.cvtColor(bgr, cv2.COLOR_BGR2GRAY)
    # Lam muot de bo nhieu cam bien truoc khi nguong hoa.
    blur = cv2.GaussianBlur(gray, (7, 7), 0)
    _, mask = cv2.threshold(blur, thresh, 255, cv2.THRESH_BINARY)
    # Dong cac lo hong nho trong vung sang (icon, chu, vien).
    kernel = cv2.getStructuringElement(cv2.MORPH_RECT, (25, 25))
    mask = cv2.morphologyEx(mask, cv2.MORPH_CLOSE, kernel)
    mask = cv2.morphologyEx(mask, cv2.MORPH_OPEN, kernel)

    contours, _ = cv2.findContours(mask, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
    if not contours:
        return None
    best = max(contours, key=cv2.contourArea)
    rect = cv2.minAreaRect(best)
    (cx, cy), (w, h), angle = rect
    if w < 1 or h < 1:
        return None
    long_side, short_side = max(w, h), min(w, h)
    return {
        "area_px": int(cv2.contourArea(best)),
        "center": (round(cx, 1), round(cy, 1)),
        "size": (round(long_side, 1), round(short_side, 1)),
        "ratio_long_over_short": round(long_side / short_side, 4),
        "angle": round(angle, 2),
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--in", dest="src", required=True)
    parser.add_argument("--thresh", type=int, default=110)
    args = parser.parse_args()

    bgr = cv2.imread(args.src)
    if bgr is None:
        print(f"Khong doc duoc {args.src}", file=sys.stderr)
        return 1

    h, w = bgr.shape[:2]
    print(f"Anh {w}x{h}")

    for t in (args.thresh, 90, 130, 150):
        r = largest_bright_rect(bgr, t)
        if r is None:
            print(f"  nguong {t:3d}: khong thay vung sang")
            continue
        ratio = r["ratio_long_over_short"]
        # 800x1280 -> 1.600 ; 480x640 -> 1.333 ; 16:9 -> 1.778
        print(
            f"  nguong {t:3d}: tam={r['center']} canh=({r['size'][0]}x{r['size'][1]}) "
            f"ti le dai/ngan={ratio:.3f} goc={r['angle']} dien tich={r['area_px']}px"
        )

    print()
    print("Moс so sanh ti le dai/ngan:")
    print("  10.1\" 800x1280 = 1.600")
    print("  2.8\"  480x640  = 1.333")
    print("  16:9          = 1.778")
    print("  (anh chup nghieng: ti le bi keo, chi tin khi goc ~0 hoac ~90)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
