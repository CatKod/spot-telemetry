"""Chup mot khung hinh tu webcam laptop de kiem tra man hinh ESP32-P4.

Cach dung:
    python tools/camera/capture_frame.py [--index 0] [--out D:\\Temp\\p4_frame.jpg]
"""

import argparse
import os
import sys

import cv2


def main() -> int:
    parser = argparse.ArgumentParser(description="Chup 1 khung hinh tu webcam")
    parser.add_argument("--index", type=int, default=0, help="Chi so camera (mac dinh 0)")
    parser.add_argument("--out", default=r"D:\Temp\p4_frame.jpg", help="Duong dan file anh")
    parser.add_argument("--warmup", type=int, default=10, help="So frame bo qua de camera on dinh")
    parser.add_argument("--width", type=int, default=1920)
    parser.add_argument("--height", type=int, default=1080)
    args = parser.parse_args()

    out_dir = os.path.dirname(args.out)
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)

    # CAP_DSHOW: backend DirectShow cua Windows, mo camera nhanh hon MSMF.
    cap = cv2.VideoCapture(args.index, cv2.CAP_DSHOW)
    if not cap.isOpened():
        cap.release()
        cap = cv2.VideoCapture(args.index)
    if not cap.isOpened():
        print(f"Khong mo duoc camera index={args.index}", file=sys.stderr)
        return 1

    cap.set(cv2.CAP_PROP_FRAME_WIDTH, args.width)
    cap.set(cv2.CAP_PROP_FRAME_HEIGHT, args.height)

    frame = None
    for _ in range(max(1, args.warmup)):
        ok, f = cap.read()
        if ok:
            frame = f
    cap.release()

    if frame is None:
        print("Khong doc duoc frame nao", file=sys.stderr)
        return 1

    cv2.imwrite(args.out, frame)
    h, w = frame.shape[:2]
    print(f"OK {args.out} {w}x{h}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
