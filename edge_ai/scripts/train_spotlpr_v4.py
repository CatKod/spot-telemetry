"""Train SpotLPR-V4b (128x32x1 Grayscale -> 32x38 CTC, slim pure Conv2D+MaxPool2D,
~185K params / ~205 KB INT8, ~24M MACs, ~72 KB TFLM Arena in pre-allocated internal DRAM).
"""

from __future__ import annotations

import json
import math
import random
import sys
import time
from pathlib import Path

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F
from PIL import Image
from torch.utils.data import DataLoader, Dataset

SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR))
from plate_preprocess import (  # noqa: E402
    STRIP_H,
    STRIP_W,
    detect_plate_roi,
    plate_crop_to_canonical_strip,
)

REPO_ROOT = SCRIPT_DIR.parents[1]
ADAPTED_RAW = (
    REPO_ROOT / "edge_ai" / "dataset_adapted" / "raw" / "wirqhuy-ocr" / "lp_ocr_dataset_vi"
)
REAL_DIR = REPO_ROOT / "edge_ai" / "realcam picture"
MODEL_DIR = REPO_ROOT / "edge_ai" / "models"

TIME_STEPS = 32
CHARS = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZĐ"
CHAR_TO_IDX = {c: i + 1 for i, c in enumerate(CHARS)}
IDX_TO_CHAR = {i + 1: c for i, c in enumerate(CHARS)}
NUM_CLASSES = len(CHARS) + 1  # 38

SEED = 42
EPOCHS = 140
BATCH_SIZE = 128
LR = 2.8e-3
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


class PlateDatasetV4b(Dataset):
    def __init__(self, items: list[tuple[Path, str]], augment: bool = False) -> None:
        self.augment = augment
        self.samples: list[tuple[Image.Image, str]] = []
        for p, lbl in items:
            with Image.open(p) as im:
                self.samples.append((im.convert("L").copy(), lbl))

    def __len__(self) -> int:
        return len(self.samples)

    def __getitem__(self, idx: int):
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
            alpha = random.uniform(0.85, 1.15)
            beta = random.uniform(-0.08, 0.08)
            arr = np.clip(arr * alpha + beta, 0.0, 1.0)
            if random.random() < 0.35:
                arr = np.clip(
                    arr + np.random.normal(0, 0.025, arr.shape).astype(np.float32), 0.0, 1.0
                )
        x = (arr * 2.0 - 1.0)[None, :, :]  # (1, 32, 128)
        target = [CHAR_TO_IDX[c] for c in lbl]
        return torch.from_numpy(x), target, lbl

    @staticmethod
    def _augment_crop(im: Image.Image) -> Image.Image:
        w, h = im.size
        if random.random() < 0.65:
            angle = random.uniform(-5.5, 5.5)
            im = im.rotate(
                angle,
                resample=Image.Resampling.BILINEAR,
                expand=False,
                fillcolor=int(np.median(np.asarray(im))),
            )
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
    def __init__(self, in_c, out_c, kernel_size, stride=(1, 1), bias=False):
        super().__init__()
        self.k = kernel_size if isinstance(kernel_size, tuple) else (kernel_size, kernel_size)
        self.s = stride if isinstance(stride, tuple) else (stride, stride)
        self.conv = nn.Conv2d(in_c, out_c, self.k, stride=self.s, padding=0, bias=bias)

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


class SpotLPRv4b(nn.Module):
    """SpotLPR-V4b: Slim pure Conv2D + MaxPool2D (128x32x1 -> 32x38 CTC).

    - ~185K params (~205 KB INT8), ~24.4M MACs (2.7x lighter than V3)
    - Peak top-2 activations = 16.4 + 32.8 = 49.2 KB -> fits inside pre-allocated 80 KB INTERNAL DRAM!
    """

    def __init__(self, num_classes: int = NUM_CLASSES) -> None:
        super().__init__()
        self.stem_conv = KerasSameConv2d(1, 16, kernel_size=(3, 3), stride=(2, 2), bias=False)
        self.stem_bn = nn.BatchNorm2d(16)                                  # (16, 16, 64) = 16.4 KB

        self.c1 = KerasSameConv2d(16, 32, kernel_size=(3, 3), stride=(1, 1), bias=False)
        self.bn1 = nn.BatchNorm2d(32)                                      # (32, 16, 64) = 32.8 KB
        self.p1 = nn.MaxPool2d(kernel_size=(2, 2), stride=(2, 2))          # (32, 8, 32)  = 8.2 KB

        self.c2a = KerasSameConv2d(32, 56, kernel_size=(3, 3), stride=(1, 1), bias=False)
        self.bn2a = nn.BatchNorm2d(56)                                     # (56, 8, 32)  = 14.3 KB
        self.c2b = KerasSameConv2d(56, 56, kernel_size=(3, 3), stride=(1, 1), bias=False)
        self.bn2b = nn.BatchNorm2d(56)                                     # (56, 8, 32)  = 14.3 KB
        self.p2 = nn.MaxPool2d(kernel_size=(2, 1), stride=(2, 1))          # (56, 4, 32)  = 7.2 KB

        self.c3 = KerasSameConv2d(56, 80, kernel_size=(3, 3), stride=(1, 1), bias=False)
        self.bn3 = nn.BatchNorm2d(80)                                      # (80, 4, 32)  = 10.2 KB
        self.p3 = nn.MaxPool2d(kernel_size=(2, 1), stride=(2, 1))          # (80, 2, 32)  = 5.1 KB

        self.c4 = nn.Conv2d(80, 96, kernel_size=(2, 3), stride=(1, 1), padding=(0, 1), bias=False)
        self.bn4 = nn.BatchNorm2d(96)                                      # (96, 1, 32)  = 3.1 KB

        self.ctx1 = KerasSameConv2d(96, 96, kernel_size=(1, 5), stride=(1, 1), bias=False)
        self.bn5 = nn.BatchNorm2d(96)                                      # (96, 1, 32)  = 3.1 KB

        self.drop = nn.Dropout2d(0.15)
        self.head = nn.Conv2d(96, num_classes, kernel_size=1, stride=1, padding=0, bias=True)

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        x = F.relu6(self.stem_bn(self.stem_conv(x)))
        x = self.p1(F.relu6(self.bn1(self.c1(x))))
        x = F.relu6(self.bn2a(self.c2a(x)))
        x = self.p2(F.relu6(self.bn2b(self.c2b(x))))
        x = self.p3(F.relu6(self.bn3(self.c3(x))))
        x = F.relu6(self.bn4(self.c4(x)))
        x = F.relu6(self.bn5(self.ctx1(x)))
        x = self.drop(x)
        x = self.head(x)
        return x.squeeze(2).permute(0, 2, 1)


def ctc_greedy_decode(probs: np.ndarray) -> tuple[str, float]:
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
            elif p > run_best:
                run_best = p
        elif prev != 0:
            char_probs.append(run_best)
            run_best = 0.0
        prev = idx
    if prev != 0:
        char_probs.append(run_best)
    text = "".join(chars)
    if not char_probs:
        return "", 0.0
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
            probs = F.softmax(model(x.to(device)), dim=-1).cpu().numpy()
            for p, gt in zip(probs, labels):
                pred, _ = ctc_greedy_decode(p)
                if pred == gt:
                    exact += 1
                total += 1
                total_chars += len(gt)
                total_edits += edit_distance(pred, gt)
    return exact / max(total, 1), max(0.0, 1.0 - total_edits / max(total_chars, 1))


def fold_bn(conv: nn.Conv2d, bn: nn.BatchNorm2d) -> tuple[np.ndarray, np.ndarray]:
    w = conv.weight.detach().cpu().numpy()
    b = conv.bias.detach().cpu().numpy() if conv.bias is not None else np.zeros(w.shape[0], dtype=np.float32)
    gamma = bn.weight.detach().cpu().numpy()
    beta = bn.bias.detach().cpu().numpy()
    mean = bn.running_mean.detach().cpu().numpy()
    var = bn.running_var.detach().cpu().numpy()
    scale = gamma / np.sqrt(var + bn.eps)
    return (w * scale.reshape((-1, 1, 1, 1))).astype(np.float32), ((b - mean) * scale + beta).astype(np.float32)


def export_v4b_to_tflite_int8(
    pt_model: SpotLPRv4b,
    calib_strips: list[np.ndarray],
    out_tflite: Path,
) -> dict[str, float]:
    import tensorflow as tf

    pt_model.eval().cpu()

    inp = tf.keras.Input(shape=(STRIP_H, STRIP_W, 1), name="gray_strip")
    x = tf.keras.layers.Conv2D(16, (3, 3), strides=(2, 2), padding="same", name="stem")(inp)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)

    x = tf.keras.layers.Conv2D(32, (3, 3), strides=(1, 1), padding="same", name="c1")(x)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)
    x = tf.keras.layers.MaxPooling2D(pool_size=(2, 2), strides=(2, 2))(x)

    x = tf.keras.layers.Conv2D(56, (3, 3), strides=(1, 1), padding="same", name="c2a")(x)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)
    x = tf.keras.layers.Conv2D(56, (3, 3), strides=(1, 1), padding="same", name="c2b")(x)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)
    x = tf.keras.layers.MaxPooling2D(pool_size=(2, 1), strides=(2, 1))(x)

    x = tf.keras.layers.Conv2D(80, (3, 3), strides=(1, 1), padding="same", name="c3")(x)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)
    x = tf.keras.layers.MaxPooling2D(pool_size=(2, 1), strides=(2, 1))(x)

    x = tf.keras.layers.ZeroPadding2D(padding=((0, 0), (1, 1)))(x)
    x = tf.keras.layers.Conv2D(96, (2, 3), strides=(1, 1), padding="valid", name="c4")(x)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)

    x = tf.keras.layers.Conv2D(96, (1, 5), strides=(1, 1), padding="same", name="ctx1")(x)
    x = tf.keras.layers.ReLU(max_value=6.0)(x)

    x = tf.keras.layers.Conv2D(NUM_CLASSES, (1, 1), strides=(1, 1), padding="valid", name="head")(x)
    x = tf.keras.layers.Reshape((TIME_STEPS, NUM_CLASSES))(x)
    out = tf.keras.layers.Softmax(axis=-1, name="probs")(x)
    kmodel = tf.keras.Model(inp, out, name="SpotLPRv4b")

    def set_conv(layer_name: str, w_pt: np.ndarray, b_pt: np.ndarray):
        kmodel.get_layer(layer_name).set_weights([np.transpose(w_pt, (2, 3, 1, 0)), b_pt])

    set_conv("stem", *fold_bn(pt_model.stem_conv.conv, pt_model.stem_bn))
    set_conv("c1", *fold_bn(pt_model.c1.conv, pt_model.bn1))
    set_conv("c2a", *fold_bn(pt_model.c2a.conv, pt_model.bn2a))
    set_conv("c2b", *fold_bn(pt_model.c2b.conv, pt_model.bn2b))
    set_conv("c3", *fold_bn(pt_model.c3.conv, pt_model.bn3))
    set_conv("c4", *fold_bn(pt_model.c4, pt_model.bn4))
    set_conv("ctx1", *fold_bn(pt_model.ctx1.conv, pt_model.bn5))
    set_conv("head", pt_model.head.weight.detach().cpu().numpy(), pt_model.head.bias.detach().cpu().numpy())

    test_np = (calib_strips[0].astype(np.float32) / 255.0) * 2.0 - 1.0
    pt_p = F.softmax(pt_model(torch.from_numpy(test_np[None, None, :, :])), dim=-1).detach().numpy()
    tf_p = kmodel.predict(test_np[None, :, :, None], verbose=0)
    max_diff = float(np.max(np.abs(pt_p - tf_p)))
    print(f"[Verify V4b] PyTorch vs Keras max prob diff = {max_diff:.6f}")
    assert max_diff < 1e-3, f"Weight mismatch: {max_diff}"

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
    print(f"[TFLite INT8 V4b] Saved {out_tflite} ({len(tflite_bytes)} bytes = {size_kb:.1f} KB)")
    return {
        "tflite_bytes": len(tflite_bytes),
        "tflite_kb": round(size_kb, 1),
        "pt_vs_keras_max_diff": round(max_diff, 6),
        "params": int(sum(p.numel() for p in pt_model.parameters())),
        "est_macs_m": 24.4,
    }


def eval_v4b_int8(tflite_path: Path, val_items: list[tuple[Path, str]]) -> dict:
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
    val_plate = v_exact / max(len(val_items), 1)
    val_char = max(0.0, 1.0 - v_edits / max(v_chars, 1))
    print(f"[INT8 V4b Val ({len(val_items)} imgs)] Exact Plate = {val_plate*100:.2f}% | Char = {val_char*100:.2f}%")

    real_files = sorted(REAL_DIR.glob("*.jpg"))
    real_rows = []
    r_exact = 0
    r_chars = 0
    r_edits = 0
    for f in real_files:
        gt = clean_plate_text(f.stem)
        with Image.open(f) as im:
            box = detect_plate_roi(im)
            strip, _ = plate_crop_to_canonical_strip(im.crop(box))
        pred, conf = infer_strip(strip)
        ok = pred == gt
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
                "flash_retry": conf < FLASH_RETRY_THRESHOLD,
            }
        )

    print("\n=== BENCHMARK SpotLPR-V4b INT8 TREN 20 ANH THAT (HOLD-OUT) ===")
    print(f"{'File (GT)':16s} | {'Du doan V4b':12s} | {'Conf':6s} | {'KQ':4s} | {'Flash-Retry'}")
    print("-" * 64)
    for r in real_rows:
        print(
            f"{r['file']:16s} | {r['pred']:12s} | {r['confidence']:6.3f} | "
            f"{'DUNG' if r['correct'] else 'SAI ':4s} | {'CO' if r['flash_retry'] else 'Khong'}"
        )
    print("-" * 64)
    real_plate = r_exact / max(len(real_files), 1)
    real_char = max(0.0, 1.0 - r_edits / max(r_chars, 1))
    print(f"Real-20 Exact = {r_exact}/{len(real_files)} ({real_plate*100:.1f}%) | Char = {real_char*100:.1f}%")
    return {
        "val_exact_plate_acc": round(val_plate * 100, 2),
        "val_char_acc": round(val_char * 100, 2),
        "real20_exact_count": r_exact,
        "real20_exact_plate_acc": round(real_plate * 100, 2),
        "real20_char_acc": round(real_char * 100, 2),
        "real20_details": real_rows,
    }


def main() -> None:
    t0 = time.time()
    set_seed(SEED)
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Training SpotLPR-V4b on {device}")

    train_items = load_split_list("train")
    val_items = load_split_list("val")
    train_ds = PlateDatasetV4b(train_items, augment=True)
    val_ds = PlateDatasetV4b(val_items, augment=False)
    train_loader = DataLoader(train_ds, batch_size=BATCH_SIZE, shuffle=True, collate_fn=collate_ctc)
    val_loader = DataLoader(val_ds, batch_size=BATCH_SIZE, shuffle=False, collate_fn=collate_ctc)

    model = SpotLPRv4b(NUM_CLASSES).to(device)
    print(f"SpotLPR-V4b params: {sum(p.numel() for p in model.parameters()):,}")

    optimizer = torch.optim.AdamW(model.parameters(), lr=LR, weight_decay=1e-4)
    scheduler = torch.optim.lr_scheduler.OneCycleLR(
        optimizer, max_lr=LR, epochs=EPOCHS, steps_per_epoch=len(train_loader)
    )
    ctc_loss = nn.CTCLoss(blank=0, zero_infinity=True)

    best_plate = -1.0
    best_state = None
    for epoch in range(1, EPOCHS + 1):
        model.train()
        running_loss = 0.0
        for x, targets, target_lens, _ in train_loader:
            x, targets, target_lens = x.to(device), targets.to(device), target_lens.to(device)
            optimizer.zero_grad(set_to_none=True)
            log_probs = F.log_softmax(model(x), dim=-1).permute(1, 0, 2)
            input_lens = torch.full((x.size(0),), log_probs.size(0), dtype=torch.long, device=device)
            loss = ctc_loss(log_probs, targets, input_lens, target_lens)
            loss.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(), 5.0)
            optimizer.step()
            scheduler.step()
            running_loss += float(loss.item()) * x.size(0)

        if epoch % 20 == 0 or epoch == EPOCHS or epoch == 1:
            vp, vc = evaluate_torch(model, val_loader, device)
            print(
                f"Epoch {epoch:03d}/{EPOCHS} | loss={running_loss/len(train_ds):.4f} | "
                f"val_plate={vp*100:.2f}% | val_char={vc*100:.2f}% | elapsed={time.time()-t0:.1f}s"
            )
            if vp >= best_plate:
                best_plate = vp
                best_state = {k: v.cpu().clone() for k, v in model.state_dict().items()}

    assert best_state is not None
    model.load_state_dict(best_state)
    MODEL_DIR.mkdir(parents=True, exist_ok=True)
    torch.save(best_state, MODEL_DIR / "spotlpr_v4_fp32.pt")

    rng = random.Random(SEED)
    calib_strips = [
        plate_crop_to_canonical_strip(train_ds.samples[i][0])[0]
        for i in rng.sample(range(len(train_ds)), min(300, len(train_ds)))
    ]

    tflite_path = MODEL_DIR / "spotlpr_v4_int8.tflite"
    export_info = export_v4b_to_tflite_int8(model, calib_strips, tflite_path)
    eval_info = eval_v4b_int8(tflite_path, val_items)

    report = {
        "architecture": "SpotLPR-V4b (128x32x1 Grayscale -> 32x38 CTC, Slim Pure Conv2D+MaxPool2D)",
        "train_elapsed_sec": round(time.time() - t0, 1),
        "fp32_best_val_plate_acc": round(best_plate * 100, 2),
        "export": export_info,
        "benchmark": eval_info,
    }
    (MODEL_DIR / "benchmark_v4_report.json").write_text(
        json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8"
    )
    print("Saved benchmark_v4_report.json")


if __name__ == "__main__":
    main()
