"""Host unit test verifying C plate_preprocess.c matches Python plate_preprocess.py."""

from __future__ import annotations

import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parents[1]
sys.path.insert(0, str(SCRIPT_DIR))
from plate_preprocess import detect_plate_roi, plate_crop_to_canonical_strip  # noqa: E402

C_DIR = REPO_ROOT / "edge_ai" / "cam_stream_ota" / "main"
C_SRC = C_DIR / "plate_preprocess.c"
REAL_DIR = REPO_ROOT / "edge_ai" / "realcam picture"

HARNESS_C = r"""
#include <stdio.h>
#include <stdlib.h>
#include "plate_preprocess.h"

int main(int argc, char **argv) {
    if (argc < 5) return 2;
    int w = atoi(argv[2]);
    int h = atoi(argv[3]);
    uint8_t *gray = (uint8_t *)malloc((size_t)(w * h));
    if (!gray) return 3;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 4;
    if (fread(gray, 1, (size_t)(w * h), f) != (size_t)(w * h)) { fclose(f); return 5; }
    fclose(f);

    plate_roi_t roi;
    plate_detect_roi_gray(gray, w, h, &roi);
    uint8_t strip[PLATE_STRIP_SIZE];
    bool is2 = plate_crop_to_strip(gray, w, h, &roi, strip);
    printf("%d %d %d %d %d\n", roi.x0, roi.y0, roi.x1, roi.y1, is2 ? 1 : 0);

    FILE *fo = fopen(argv[4], "wb");
    if (!fo) return 6;
    fwrite(strip, 1, PLATE_STRIP_SIZE, fo);
    fclose(fo);

    const char *tests[] = {"30F46564", "PC3268", "51AOO53O", "84"};
    float confs[] = {0.99f, 0.99f, 0.90f, 0.80f};
    for (int i = 0; i < 4; i++) {
        char outp[24];
        float outc = 0.0f;
        plate_vn_postprocess(tests[i], confs[i], outp, sizeof(outp), &outc);
        printf("POST:%s->%s:%.2f\n", tests[i], outp, outc);
    }
    free(gray);
    return 0;
}
"""


def main() -> None:
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        harness = tmp / "harness.c"
        exe = tmp / "harness.exe"
        harness.write_text(HARNESS_C, encoding="utf-8")
        subprocess.run(
            ["gcc", "-O2", "-I", str(C_DIR), str(harness), str(C_SRC), "-lm", "-o", str(exe)],
            check=True,
        )

        last_lines: list[str] = []
        for fname in ("29A60225.jpg", "30F46564.jpg", "PC3268.jpg"):
            im = Image.open(REAL_DIR / fname).convert("L")
            w, h = im.size
            in_raw = tmp / "in.raw"
            out_raw = tmp / "out.raw"
            in_raw.write_bytes(np.asarray(im, dtype=np.uint8).tobytes())

            res = subprocess.run(
                [str(exe), str(in_raw), str(w), str(h), str(out_raw)],
                capture_output=True,
                text=True,
                check=True,
            )
            lines = res.stdout.strip().splitlines()
            last_lines = lines[1:]
            parts = [int(x) for x in lines[0].split()]
            c_box, c_2l = tuple(parts[:4]), bool(parts[4])
            c_strip = np.frombuffer(out_raw.read_bytes(), dtype=np.uint8).reshape(32, 128)

            py_box = detect_plate_roi(im)
            py_strip, py_2l = plate_crop_to_canonical_strip(im.crop(py_box))
            mae = float(np.mean(np.abs(py_strip.astype(np.float32) - c_strip.astype(np.float32))))
            box_diff = max(abs(a - b) for a, b in zip(py_box, c_box))
            print(
                f"{fname:14s} | Py={py_box}({'2L' if py_2l else '1L'}) | "
                f"C={c_box}({'2L' if c_2l else '1L'}) | box_diff={box_diff}px | strip_MAE={mae:.2f}/255"
            )
            assert py_2l == c_2l
            assert box_diff <= 16
            assert mae < 12.0

        for line in last_lines:
            print(" ", line)
        print("ALL C vs Python unit tests PASSED!")


if __name__ == "__main__":
    main()
