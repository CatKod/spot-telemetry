"""Tim dau hieu dac trung cua UI tren anh webcam.

Neu man hinh dang hien UI thi phai thay 10 o mau xanh la (#1f7a4c). Do la dau
hieu manh hon "do sang trung binh" — mot tam nen den hay mot to giay trang deu
co the lam luma tang, nhung chi UI moi co 10 mang xanh la deu nhau.

Nguong HSV duoc noi rong vi anh chup qua camera bi anh huong anh sang phong va
goc nghieng; muc tieu la tra loi "co/khong", khong phai do mau chinh xac.

Cach dung:
    python tools/camera/detect_ui.py --in D:\\Temp\\p4_fixed.jpg
"""

import argparse
import sys

import cv2
import numpy as np


def count_green_blobs(bgr: np.ndarray) -> tuple:
    hsv = cv2.cvtColor(bgr, cv2.COLOR_BGR2HSV)
    # Xanh la cua #1f7a4c: hue ~150 do OpenCV (0..179) ~ hue 75..95.
    lower = np.array([60, 80, 40])
    upper = np.array([100, 255, 255])
    mask = cv2.inRange(hsv, lower, upper)

    kernel = cv2.getStructuringElement(cv2.MORPH_RECT, (5, 5))
    mask = cv2.morphologyEx(mask, cv2.MORPH_CLOSE, kernel)
    mask = cv2.morphologyEx(mask, cv2.MORPH_OPEN, kernel)

    contours, _ = cv2.findContours(mask, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
    areas = sorted((cv2.contourArea(c) for c in contours), reverse=True)
    # O tren panel 800x1280 chiem ~1.5% dien tich man hinh; trong anh webcam
    # man hinh chiem mot phan khung, nen nguong 150 px la du de loai nhieu.
    significant = [a for a in areas if a >= 150]
    return len(significant), significant[:12], int(mask.sum() / 255)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--in", dest="src", required=True)
    args = parser.parse_args()

    bgr = cv2.imread(args.src)
    if bgr is None:
        print(f"Khong doc duoc {args.src}", file=sys.stderr)
        return 1

    n, areas, px = count_green_blobs(bgr)
    print(f"Anh: {args.src}")
    print(f"Mang xanh la >= 150px: {n}")
    print(f"Tong dien tich xanh la: {px} px")
    if areas:
        print("Dien tich tung mang (lon nhat truoc): " + ", ".join(f"{a:.0f}" for a in areas))

    print()
    if n >= 8:
        print("KET LUAN: rat co the UI DANG HIEN (>=8 o xanh la, dung bang 10 o).")
    elif n >= 3:
        print("KET LUAN: co mang xanh la nhung khong du 10 o — xem lai anh/goc chup.")
    else:
        print("KET LUAN: KHONG thay UI. Man hinh co the van toi, hoac nam ngoai khung hinh.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
