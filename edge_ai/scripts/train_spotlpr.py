"""Train SpotLPR-Tiny (Grayscale 128x32 -> 32x38 CTC) on RTX 3050 GPU,
export folded weights to Keras, quantize to full-integer INT8 TFLite,
and benchmark on validation set + 20 real ESP32-CAM hold-out photos.
"""

from __future__ import annotations

import json
import math
import os
import random
import re
import sys
import time
from pathlib import Path

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F
from PIL import Image
from torch.utils.data import DataLoader, Dataset

# Allow importing sibling plate_preprocess.py
SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR))
from plate_preprocess import (  # noqa: E402
    STRIP_H,
    STRIP_W,
    detect_plate_roi,
    normalize_contrast,
    plate_crop_to_canonical_strip,
)

REPO_ROOT = SCRIPT_DIR.parents[1]
ADAPTED_RAW = (
    REPO_ROOT / "edge_ai" / "dataset_adapted" / "raw" / "wirqhuy-ocr" / "lp_ocr_dataset_vi"
)
REAL_DIR = REPO_ROOT / "edge_ai" / "realcam picture"
MODEL_DIR = REPO_ROOT / "edge_ai" / "models"

# Index 0 = CTC blank; indices 1..37 = 0-9, A-Z, Đ
CHARS = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZĐ"
CHAR_TO_IDX = {c: i + 1 for i, c in enumerate(CHARS)}
IDX_TO_CHAR = {i + 1: c for i, c in enumerate(CHARS)}
NUM_CLASSES = len(CHARS) + 1  # 38

SEED = 42
EPOCHS = 140
BATCH_SIZE = 128
LR = 2.5e-3
FLASH_RETRY_THRESHOLD = 0.75


def set_seed(seed: int) -> None:
    random.seed(seed)
    np.random.seed(seed)
    torch.manual_seed(seed)
    if torch.cuda.is_available():
        torch.cuda.manual_seed_all(seed)


def clean_plate_text(text: str) -> str:
    text = text.upper().strip()
    return "".join(c for c in text if c in CHAR_TO_IDX)


def load_split_list(split: str) -> list[tuple[Path, str]]:
    lbl_file = ADAPTED_RAW / "labels" / f"{split}.txt"
    items: list[tuple[Path, str]] = []
    for line in lbl_file.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line:
            continue
        parts = line.split("\t")
        if len(parts) < 2:
            parts = line.split(None, 1)
        if len(parts) < 2:
            continue
        rel_img, raw_label = parts[0].strip(), parts[1].strip()
        label = clean_plate_text(raw_label)
        img_path = ADAPTED_RAW / rel_img
        if label and img_path.exists():
            items.append((img_path, label))
    return items


class PlateDataset(Dataset):
    def __init__(self, items: list[tuple[Path, str]], augment: bool = False) -> None:
        self.augment = augment
        self.samples: list[tuple[Image.Image, str]] = []
        # Preload grayscale crops into RAM (~15 MB total -> blazing fast GPU epochs!)
        for p, lbl in items:
            with Image.open(p) as im:
                self.samples.append((im.convert("L").copy(), lbl))

    def __len__(self) -> int:
        return len(self.samples)

    def __getitem__(self, idx: int) -> tuple[torch.Tensor, list[int], str]:
        im, lbl = self.samples[idx]
        if self.augment:
            im = self._augment_crop(im)
            split_ratio = random.uniform(0.46, 0.54)
            overlap = random.uniform(0.04, 0.10)
        else:
            split_ratio = 0.50
            overlap = 0.06

        strip_u8, _ = plate_crop_to_canonical_strip(
            im, split_ratio=split_ratio, overlap=overlap
        )
        arr = strip_u8.astype(np.float32) / 255.0

        if self.augment:
            # Mild exposure/contrast/noise jitter AFTER contrast stretch
            alpha = random.uniform(0.85, 1.15)
            beta = random.uniform(-0.08, 0.08)
            arr = np.clip(arr * alpha + beta, 0.0, 1.0)
            if random.random() < 0.35:
                arr = np.clip(arr + np.random.normal(0, 0.025, arr.shape).astype(np.float32), 0.0, 1.0)

        # Normalize to [-1, 1]
        x = (arr * 2.0 - 1.0)[None, :, :]  # (1, 32, 128)
        target = [CHAR_TO_IDX[c] for c in lbl]
        return torch.from_numpy(x), target, lbl

    @staticmethod
    def _augment_crop(im: Image.Image) -> Image.Image:
        w, h = im.size
        # Slight random rotation (-5..+5 deg)
        if random.random() < 0.65:
            angle = random.uniform(-5.0, 5.0)
            im = im.rotate(angle, resample=Image.Resampling.BILINEAR, expand=False, fillcolor=int(np.median(np.asarray(im))))
        # Slight random margin crop or dark/gray border pad (simulates Stage-1 ROI jitter)
        if random.random() < 0.70:
            dx = int(round(w * random.uniform(-0.05, 0.06)))
            dy = int(round(h * random.uniform(-0.05, 0.06)))
            if dx >= 0 and dy >= 0:
                bg = int(random.uniform(25, 90))
                padded = Image.new("L", (w + 2 * dx, h + 2 * dy), bg)
                padded.paste(im, (dx, dy))
                im = padded
            else:
                x0 = max(0, -dx)
                y0 = max(0, -dy)
                x1 = min(w, w - max(0, -dx))
                y1 = min(h, h - max(0, -dy))
                if x1 - x0 >= 12 and y1 - y0 >= 8:
                    im = im.crop((x0, y0, x1, y1))
        return im


def collate_ctc(batch):
    xs, targets, labels = zip(*batch)
    x_tensor = torch.stack(xs, dim=0)
    target_lens = torch.tensor([len(t) for t in targets], dtype=torch.long)
    flat_targets = torch.tensor([c for t in targets for c in t], dtype=torch.long)
    return x_tensor, flat_targets, target_lens, list(labels)


class KerasSameConv2d(nn.Module):
    """Conv2d whose padding matches TensorFlow/Keras padding='same' BIT-FOR-BIT."""

    def __init__(self, in_c, out_c, kernel_size, stride=(1, 1), groups=1, bias=False):
        super().__init__()
        self.k = kernel_size if isinstance(kernel_size, tuple) else (kernel_size, kernel_size)
        self.s = stride if isinstance(stride, tuple) else (stride, stride)
        self.conv = nn.Conv2d(in_c, out_c, self.k, stride=self.s, padding=0, groups=groups, bias=bias)

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        _, _, ih, iw = x.shape
        oh = math.ceil(ih / self.s[0])
        ow = math.ceil(iw / self.s[1])
        pad_h = max((oh - 1) * self.s[0] + self.k[0] - ih, 0)
        pad_w = max((ow - 1) * self.s[1] + self.k[1] - iw, 0)
        pad_top = pad_h // 2
        pad_bot = pad_h - pad_top
        pad_left = pad_w // 2
        pad_right = pad_w - pad_left
        if pad_h > 0 or pad_w > 0:
            x = F.pad(x, (pad_left, pad_right, pad_top, pad_bot))
        return self.conv(x)


class DSBlock(nn.Module):
    def __init__(self, in_c: int, out_c: int, k=(3, 3), s=(1, 1), valid_h: bool = False):
        super().__init__()
        self.valid_h = valid_h
        self.k = k if isinstance(k, tuple) else (k, k)
        self.s = s if isinstance(s, tuple) else (s, s)
        if valid_h:
            # Valid along H (collapse H=2->1), same along W
            self.dw = nn.Conv2d(in_c, in_c, self.k, stride=self.s, padding=(0, self.k[1] // 2), groups=in_c, bias=False)
        else:
            self.dw = KerasSameConv2d(in_c, in_c, self.k, stride=self.s, groups=in_c, bias=False)
        self.bn1 = nn.BatchNorm2d(in_c)
        self.pw = nn.Conv2d(in_c, out_c, kernel_size=1, stride=1, padding=0, bias=False)
        self.bn2 = nn.BatchNorm2d(out_c)

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        x = F.relu6(self.bn1(self.dw(x)))
        x = F.relu6(self.bn2(self.pw(x)))
        return x


class SpotLPRTiny(nn.Module):
    """SpotLPR-V3: Deeper VGG-style Conv2D + MaxPool2D CTC OCR for ESP32-D0WD-V3.

    ~435K params -> ~455 KB INT8 TFLite (< 500 KB), Peak Arena ~120 KB DRAM (< 137 KB).
    """

    def __init__(self, num_classes: int = NUM_CLASSES) -> None:
        super().__init__()
        self.stem_conv = KerasSameConv2d(1, 24, kernel_size=(3, 3), stride=(2, 2), bias=False)
        self.stem_bn = nn.BatchNorm2d(24)                                  # (24, 16, 64)

        self.c1 = KerasSameConv2d(24, 48, kernel_size=(3, 3), stride=(1, 1), bias=False)
        self.bn1 = nn.BatchNorm2d(48)                                      # (48, 16, 64)
        self.p1 = nn.MaxPool2d(kernel_size=(2, 2), stride=(2, 2))          # (48, 8, 32)

        self.c2a = KerasSameConv2d(48, 80, kernel_size=(3, 3), stride=(1, 1), bias=False)
        self.bn2a = nn.BatchNorm2d(80)                                     # (80, 8, 32)
        self.c2b = KerasSameConv2d(80, 80, kernel_size=(3, 3), stride=(1, 1), bias=False)
        self.bn2b = nn.BatchNorm2d(80)                                     # (80, 8, 32)
        self.p2 = nn.MaxPool2d(kernel_size=(2, 1), stride=(2, 1))          # (80, 4, 32)

        self.c3a = KerasSameConv2d(80, 112, kernel_size=(3, 3), stride=(1, 1), bias=False)
        self.bn3a = nn.BatchNorm2d(112)                                    # (112, 4, 32)
        self.c3b = KerasSameConv2d(112, 112, kernel_size=(3, 3), stride=(1, 1), bias=False)
        self.bn3b = nn.BatchNorm2d(112)                                    # (112, 4, 32)
        self.p3 = nn.MaxPool2d(kernel_size=(2, 1), stride=(2, 1))          # (112, 2, 32)

        # Collapse H=2->1, same W=32
        self.c4 = nn.Conv2d(112, 128, kernel_size=(2, 3), stride=(1, 1), padding=(0, 1), bias=False)
        self.bn4 = nn.BatchNorm2d(128)                                     # (128, 1, 32)

        # Wide horizontal sequence context along W=32
        self.ctx1 = KerasSameConv2d(128, 128, kernel_size=(1, 5), stride=(1, 1), bias=False)
        self.bn5 = nn.BatchNorm2d(128)                                     # (128, 1, 32)

        self.drop = nn.Dropout2d(0.20)
        self.head = nn.Conv2d(128, num_classes, kernel_size=1, stride=1, padding=0, bias=True)

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        x = F.relu6(self.stem_bn(self.stem_conv(x)))
        x = self.p1(F.relu6(self.bn1(self.c1(x))))
        x = F.relu6(self.bn2a(self.c2a(x)))
        x = self.p2(F.relu6(self.bn2b(self.c2b(x))))
        x = F.relu6(self.bn3a(self.c3a(x)))
        x = self.p3(F.relu6(self.bn3b(self.c3b(x))))
        x = F.relu6(self.bn4(self.c4(x)))
        x = F.relu6(self.bn5(self.ctx1(x)))
        x = self.drop(x)
        x = self.head(x)  # (B, C, 1, T=32)
        return x.squeeze(2).permute(0, 2, 1)  # (B, T=32, C=38)


def ctc_greedy_decode(probs: np.ndarray) -> tuple[str, float]:
    """Greedy CTC decode on probs[T, C]. Returns (plate_str, confidence)."""
    idxs = np.argmax(probs, axis=-1)
    max_p = np.max(probs, axis=-1)

    chars: list[str] = []
    char_probs: list[float] = []
    prev = 0
    run_best = 0.0
    for idx, p in zip(idxs, max_p):
        idx = int(idx)
        p = float(p)
        if idx != 0:
            if idx != prev:
                if prev != 0:
                    char_probs.append(run_best)
                chars.append(IDX_TO_CHAR[idx])
                run_best = p
            else:
                if p > run_best:
                    run_best = p
        else:
            if prev != 0:
                char_probs.append(run_best)
                run_best = 0.0
        prev = idx
    if prev != 0:
        char_probs.append(run_best)

    text = "".join(chars)
    if not char_probs:
        return "", 0.0
    # Confidence = geometric mean of per-character peak probabilities
    # Penalize implausibly short plates (< 5 chars)
    conf = float(np.exp(np.mean(np.log(np.clip(char_probs, 1e-6, 1.0)))))
    if len(text) < 5:
        conf *= 0.5
    return text, conf


def edit_distance(a: str, b: str) -> int:
    dp = list(range(len(b) + 1))
    for i, ca in enumerate(a, 1):
        prev = dp[0]
        dp[0] = i
        for j, cb in enumerate(b, 1):
            cur = dp[j]
            dp[j] = min(dp[j] + 1, dp[j - 1] + 1, prev + (0 if ca == cb else 1))
            prev = cur
    return dp[-1]


def evaluate_torch(model: nn.Module, loader: DataLoader, device: torch.device) -> tuple[float, float]:
    model.eval()
    exact = 0
    total = 0
    total_chars = 0
    total_edits = 0
    with torch.no_grad():
        for x, _, _, labels in loader:
            logits = model(x.to(device))
            probs = F.softmax(logits, dim=-1).cpu().numpy()
            for p, gt in zip(probs, labels):
                pred, _ = ctc_greedy_decode(p)
                if pred == gt:
                    exact += 1
                total += 1
                total_chars += len(gt)
                total_edits += edit_distance(pred, gt)
    plate_acc = exact / max(total, 1)
    char_acc = max(0.0, 1.0 - total_edits / max(total_chars, 1))
    return plate_acc, char_acc


def fold_bn(conv: nn.Conv2d, bn: nn.BatchNorm2d) -> tuple[np.ndarray, np.ndarray]:
    w = conv.weight.detach().cpu().numpy()
    b = conv.bias.detach().cpu().numpy() if conv.bias is not None else np.zeros(w.shape[0], dtype=np.float32)
    gamma = bn.weight.detach().cpu().numpy()
    beta = bn.bias.detach().cpu().numpy()
    mean = bn.running_mean.detach().cpu().numpy()
    var = bn.running_var.detach().cpu().numpy()
    eps = bn.eps
    scale = gamma / np.sqrt(var + eps)
    w_folded = w * scale.reshape((-1, 1, 1, 1))
    b_folded = (b - mean) * scale + beta
    return w_folded.astype(np.float32), b_folded.astype(np.float32)


def export_to_tflite_int8(
    pt_model: SpotLPRTiny,
    calib_strips: list[np.ndarray],
    out_tflite: Path,
) -> dict[str, float]:
    import tensorflow as tf

    pt_model.eval().cpu()

    # Build exact mirror in tf.keras (NHWC, pure TFLite Micro built-in ops)
    inp = tf.keras.Input(shape=(STRIP_H, STRIP_W, 1), name="gray_strip")
    x = tf.keras.layers.Conv2D(24, (3, 3), strides=(2, 2), padding="same", name="stem")(inp)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)

    x = tf.keras.layers.Conv2D(48, (3, 3), strides=(1, 1), padding="same", name="c1")(x)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)
    x = tf.keras.layers.MaxPooling2D(pool_size=(2, 2), strides=(2, 2))(x)

    x = tf.keras.layers.Conv2D(80, (3, 3), strides=(1, 1), padding="same", name="c2a")(x)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)
    x = tf.keras.layers.Conv2D(80, (3, 3), strides=(1, 1), padding="same", name="c2b")(x)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)
    x = tf.keras.layers.MaxPooling2D(pool_size=(2, 1), strides=(2, 1))(x)

    x = tf.keras.layers.Conv2D(112, (3, 3), strides=(1, 1), padding="same", name="c3a")(x)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)
    x = tf.keras.layers.Conv2D(112, (3, 3), strides=(1, 1), padding="same", name="c3b")(x)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)
    x = tf.keras.layers.MaxPooling2D(pool_size=(2, 1), strides=(2, 1))(x)

    x = tf.keras.layers.ZeroPadding2D(padding=((0, 0), (1, 1)))(x)
    x = tf.keras.layers.Conv2D(128, (2, 3), strides=(1, 1), padding="valid", name="c4")(x)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)

    x = tf.keras.layers.Conv2D(128, (1, 5), strides=(1, 1), padding="same", name="ctx1")(x)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)

    x = tf.keras.layers.Conv2D(NUM_CLASSES, (1, 1), strides=(1, 1), padding="valid", name="head")(x)
    x = tf.keras.layers.Reshape((32, NUM_CLASSES))(x)
    out = tf.keras.layers.Softmax(axis=-1, name="probs")(x)
    kmodel = tf.keras.Model(inp, out, name="SpotLPRv3")

    # Copy folded PyTorch weights -> Keras
    def set_conv(layer_name: str, w_pt: np.ndarray, b_pt: np.ndarray):
        # PyTorch (O, I, kH, kW) -> Keras (kH, kW, I, O)
        w_k = np.transpose(w_pt, (2, 3, 1, 0))
        kmodel.get_layer(layer_name).set_weights([w_k, b_pt])

    set_conv("stem", *fold_bn(pt_model.stem_conv.conv, pt_model.stem_bn))
    set_conv("c1", *fold_bn(pt_model.c1.conv, pt_model.bn1))
    set_conv("c2a", *fold_bn(pt_model.c2a.conv, pt_model.bn2a))
    set_conv("c2b", *fold_bn(pt_model.c2b.conv, pt_model.bn2b))
    set_conv("c3a", *fold_bn(pt_model.c3a.conv, pt_model.bn3a))
    set_conv("c3b", *fold_bn(pt_model.c3b.conv, pt_model.bn3b))
    set_conv("c4", *fold_bn(pt_model.c4, pt_model.bn4))
    set_conv("ctx1", *fold_bn(pt_model.ctx1.conv, pt_model.bn5))

    w_h = pt_model.head.weight.detach().cpu().numpy()
    b_h = pt_model.head.bias.detach().cpu().numpy()
    set_conv("head", w_h, b_h)

    # Verify numerical equivalence PyTorch vs Keras
    test_np = (calib_strips[0].astype(np.float32) / 255.0) * 2.0 - 1.0
    pt_p = F.softmax(pt_model(torch.from_numpy(test_np[None, None, :, :])), dim=-1).detach().numpy()
    tf_p = kmodel.predict(test_np[None, :, :, None], verbose=0)
    max_diff = float(np.max(np.abs(pt_p - tf_p)))
    print(f"[Verify] PyTorch vs Keras max prob diff = {max_diff:.6f}")
    assert max_diff < 1e-3, f"Weight transfer mismatch: {max_diff}"

    # Full-Integer INT8 Post-Training Quantization
    def representative_dataset():
        for s in calib_strips:
            arr = ((s.astype(np.float32) / 255.0) * 2.0 - 1.0)[None, :, :, None]
            yield [arr]

    converter = tf.lite.TFLiteConverter.from_keras_model(kmodel)
    converter.optimizations = [tf.lite.Optimize.DEFAULT]
    converter.representative_dataset = representative_dataset
    converter.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS_INT8]
    converter.inference_input_type = tf.int8
    converter.inference_output_type = tf.int8
    tflite_bytes = converter.convert()

    out_tflite.parent.mkdir(parents=True, exist_ok=True)
    out_tflite.write_bytes(tflite_bytes)
    size_kb = len(tflite_bytes) / 1024.0
    print(f"[TFLite INT8] Saved {out_tflite} ({len(tflite_bytes)} bytes = {size_kb:.1f} KB)")

    # Estimate Peak Tensor Arena from TFLite tensor details
    interp = tf.lite.Interpreter(model_content=tflite_bytes)
    interp.allocate_tensors()
    tdetails = interp.get_tensor_details()
    act_sizes = []
    for t in tdetails:
        # Non-constant activation tensors have buffer == 0 or are intermediate
        shape = t["shape"]
        if len(shape) == 4 and shape[0] == 1:
            nbytes = int(np.prod(shape)) * np.dtype(t["dtype"]).itemsize
            act_sizes.append((t["name"], shape.tolist(), nbytes))
    act_sizes.sort(key=lambda x: x[2], reverse=True)
    top2 = sum(x[2] for x in act_sizes[:2])
    est_arena_kb = (top2 * 1.45 + 18000) / 1024.0
    print(f"[Arena Estimate] Top-2 activation tensors = {top2/1024:.1f} KB -> Est. TFLM Arena ~ {est_arena_kb:.1f} KB")
    return {
        "tflite_bytes": len(tflite_bytes),
        "tflite_kb": round(size_kb, 1),
        "pt_vs_keras_max_diff": round(max_diff, 6),
        "top2_activations_kb": round(top2 / 1024.0, 1),
        "est_tflm_arena_kb": round(est_arena_kb, 1),
        "params": int(sum(p.numel() for p in pt_model.parameters())),
    }


def run_tflite_int8_eval(
    tflite_path: Path,
    val_items: list[tuple[Path, str]],
) -> dict:
    import tensorflow as tf

    interp = tf.lite.Interpreter(model_path=str(tflite_path))
    interp.allocate_tensors()
    in_det = interp.get_input_details()[0]
    out_det = interp.get_output_details()[0]
    in_scale, in_zp = in_det["quantization"]
    out_scale, out_zp = out_det["quantization"]

    def infer_strip(strip_u8: np.ndarray) -> tuple[str, float]:
        x_f = (strip_u8.astype(np.float32) / 255.0) * 2.0 - 1.0
        x_q = np.clip(np.round(x_f / in_scale + in_zp), -128, 127).astype(np.int8)
        interp.set_tensor(in_det["index"], x_q[None, :, :, None])
        interp.invoke()
        y_q = interp.get_tensor(out_det["index"])[0]
        y_f = (y_q.astype(np.float32) - out_zp) * out_scale
        return ctc_greedy_decode(y_f)

    # 1. Validation set (1,329 adapted crops)
    v_exact = 0
    v_chars = 0
    v_edits = 0
    for p, gt in val_items:
        with Image.open(p) as im:
            strip, _ = plate_crop_to_canonical_strip(im)
        pred, _ = infer_strip(strip)
        if pred == gt:
            v_exact += 1
        v_chars += len(gt)
        v_edits += edit_distance(pred, gt)
    val_plate_acc = v_exact / max(len(val_items), 1)
    val_char_acc = max(0.0, 1.0 - v_edits / max(v_chars, 1))
    print(f"[INT8 Val ({len(val_items)} imgs)] Exact Plate Acc = {val_plate_acc*100:.2f}% | Char Acc = {val_char_acc*100:.2f}%")

    # 2. Hold-out 20 Real ESP32-CAM photos (Stage-1 ROI + Stage-2 INT8 OCR)
    real_files = sorted(REAL_DIR.glob("*.jpg"))
    real_rows = []
    r_exact = 0
    r_chars = 0
    r_edits = 0
    for f in real_files:
        gt = clean_plate_text(f.stem)
        with Image.open(f) as im:
            box = detect_plate_roi(im)
            crop = im.crop(box)
            strip, is2 = plate_crop_to_canonical_strip(crop)
        pred, conf = infer_strip(strip)
        ok = pred == gt
        flash_retry = conf < FLASH_RETRY_THRESHOLD
        if ok:
            r_exact += 1
        r_chars += len(gt)
        r_edits += edit_distance(pred, gt)
        real_rows.append(
            {
                "file": f.name,
                "gt": gt,
                "pred": pred,
                "confidence": round(conf, 4),
                "correct": ok,
                "flash_retry": flash_retry,
                "is_two_line": is2,
                "roi": list(box),
            }
        )

    real_plate_acc = r_exact / max(len(real_files), 1)
    real_char_acc = max(0.0, 1.0 - r_edits / max(r_chars, 1))

    print("\n=== BENCHMARK INT8 TREN 20 ANH THAT ESP32-CAM (HOLD-OUT) ===")
    print(f"{'File (GT)':16s} | {'Du doan INT8':12s} | {'Conf':6s} | {'KQ':4s} | {'Flash-Retry (<0.75)'}")
    print("-" * 68)
    for r in real_rows:
        print(
            f"{r['file']:16s} | {r['pred']:12s} | {r['confidence']:6.3f} | "
            f"{'DUNG' if r['correct'] else 'SAI ':4s} | {'CO (Bat Flash)' if r['flash_retry'] else 'Khong'}"
        )
    print("-" * 68)
    print(
        f"Real-20 Exact Plate Acc = {r_exact}/{len(real_files)} ({real_plate_acc*100:.1f}%) | "
        f"Char Acc = {real_char_acc*100:.1f}% | "
        f"Flash-Retry triggered = {sum(1 for r in real_rows if r['flash_retry'])}/{len(real_files)}"
    )

    return {
        "val_count": len(val_items),
        "val_exact_plate_acc": round(val_plate_acc * 100, 2),
        "val_char_acc": round(val_char_acc * 100, 2),
        "real20_exact_plate_acc": round(real_plate_acc * 100, 2),
        "real20_exact_count": r_exact,
        "real20_char_acc": round(real_char_acc * 100, 2),
        "real20_flash_retry_count": sum(1 for r in real_rows if r["flash_retry"]),
        "real20_details": real_rows,
    }


def main() -> None:
    t0 = time.time()
    set_seed(SEED)
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Training SpotLPR-Tiny on device: {device}")

    train_items = load_split_list("train")
    val_items = load_split_list("val")
    print(f"Loaded train={len(train_items)}, val={len(val_items)} from {ADAPTED_RAW}")

    train_ds = PlateDataset(train_items, augment=True)
    val_ds = PlateDataset(val_items, augment=False)
    train_loader = DataLoader(train_ds, batch_size=BATCH_SIZE, shuffle=True, collate_fn=collate_ctc)
    val_loader = DataLoader(val_ds, batch_size=BATCH_SIZE, shuffle=False, collate_fn=collate_ctc)

    model = SpotLPRTiny(NUM_CLASSES).to(device)
    n_params = sum(p.numel() for p in model.parameters())
    print(f"SpotLPR-Tiny params: {n_params:,}")

    optimizer = torch.optim.AdamW(model.parameters(), lr=LR, weight_decay=1e-4)
    scheduler = torch.optim.lr_scheduler.OneCycleLR(
        optimizer, max_lr=LR, epochs=EPOCHS, steps_per_epoch=len(train_loader)
    )
    ctc_loss = nn.CTCLoss(blank=0, zero_infinity=True)

    best_plate_acc = -1.0
    best_state = None

    for epoch in range(1, EPOCHS + 1):
        model.train()
        running_loss = 0.0
        for x, targets, target_lens, _ in train_loader:
            x = x.to(device)
            targets = targets.to(device)
            target_lens = target_lens.to(device)

            optimizer.zero_grad(set_to_none=True)
            logits = model(x)  # (B, T=32, C=38)
            log_probs = F.log_softmax(logits, dim=-1).permute(1, 0, 2)  # (T, B, C)
            input_lens = torch.full((x.size(0),), log_probs.size(0), dtype=torch.long, device=device)
            loss = ctc_loss(log_probs, targets, input_lens, target_lens)
            loss.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(), 5.0)
            optimizer.step()
            scheduler.step()
            running_loss += float(loss.item()) * x.size(0)

        if epoch % 10 == 0 or epoch == EPOCHS or epoch == 1:
            val_p, val_c = evaluate_torch(model, val_loader, device)
            avg_loss = running_loss / len(train_ds)
            print(
                f"Epoch {epoch:02d}/{EPOCHS} | loss={avg_loss:.4f} | "
                f"val_plate={val_p*100:.2f}% | val_char={val_c*100:.2f}% | "
                f"elapsed={time.time()-t0:.1f}s"
            )
            if val_p >= best_plate_acc:
                best_plate_acc = val_p
                best_state = {k: v.cpu().clone() for k, v in model.state_dict().items()}

    assert best_state is not None
    model.load_state_dict(best_state)
    MODEL_DIR.mkdir(parents=True, exist_ok=True)
    torch.save(best_state, MODEL_DIR / "spotlpr_tiny_fp32.pt")

    # Calibration dataset: 300 representative adapted ESP32-CAM strips from train set (NEVER touch real20!)
    rng = random.Random(SEED)
    calib_indices = rng.sample(range(len(train_ds)), min(300, len(train_ds)))
    calib_strips = [
        plate_crop_to_canonical_strip(train_ds.samples[i][0])[0] for i in calib_indices
    ]

    tflite_path = MODEL_DIR / "spotlpr_tiny_int8.tflite"
    export_info = export_to_tflite_int8(model, calib_strips, tflite_path)
    eval_info = run_tflite_int8_eval(tflite_path, val_items)

    report = {
        "architecture": "SpotLPR-V3 (128x32x1 Grayscale -> 32x38 CTC, 8-layer VGG-Conv2D+MaxPool2D+Softmax)",
        "charset": CHARS,
        "train_count": len(train_items),
        "val_count": len(val_items),
        "epochs": EPOCHS,
        "train_elapsed_sec": round(time.time() - t0, 1),
        "fp32_best_val_plate_acc": round(best_plate_acc * 100, 2),
        "export": export_info,
        "benchmark": eval_info,
    }
    report_path = MODEL_DIR / "benchmark_report.json"
    report_path.write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"\nSaved full benchmark report to {report_path}")


if __name__ == "__main__":
    main()
