#include "cam_plate_preprocess.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define DW 160
#define DH 120

static int cmp_float(const void *a, const void *b) {
    float fa = *(const float *)a;
    float fb = *(const float *)b;
    return (fa > fb) - (fa < fb);
}

static float percentile_f(const float *arr, int n, float pct) {
    if (n <= 0) return 0.0f;
    float *tmp = (float *)malloc((size_t)n * sizeof(float));
    if (!tmp) return arr[0];
    memcpy(tmp, arr, (size_t)n * sizeof(float));
    qsort(tmp, (size_t)n, sizeof(float), cmp_float);
    float idx = (pct / 100.0f) * (float)(n - 1);
    int lo = (int)floorf(idx);
    int hi = (int)ceilf(idx);
    float frac = idx - (float)lo;
    float val = tmp[lo] * (1.0f - frac) + tmp[hi] * frac;
    free(tmp);
    return val;
}

static uint8_t percentile_u8(const uint8_t *arr, int n, float pct) {
    uint32_t hist[256] = {0};
    for (int i = 0; i < n; i++) hist[arr[i]]++;
    float target = (pct / 100.0f) * (float)(n - 1);
    uint32_t acc = 0;
    for (int v = 0; v < 256; v++) {
        acc += hist[v];
        if ((float)acc > target) return (uint8_t)v;
    }
    return 255;
}

static void resize_bilinear_u8(
    const uint8_t *src, int sw, int sh,
    int sx0, int sy0, int cw, int ch,
    uint8_t *dst, int dw, int dh
) {
    for (int y = 0; y < dh; y++) {
        float fy = ((float)y + 0.5f) * (float)ch / (float)dh - 0.5f;
        if (fy < 0.0f) fy = 0.0f;
        if (fy > (float)(ch - 1)) fy = (float)(ch - 1);
        int y0 = (int)fy;
        int y1 = (y0 + 1 < ch) ? (y0 + 1) : (ch - 1);
        float wy = fy - (float)y0;
        const uint8_t *row0 = src + (sy0 + y0) * sw + sx0;
        const uint8_t *row1 = src + (sy0 + y1) * sw + sx0;
        uint8_t *out_row = dst + y * dw;
        for (int x = 0; x < dw; x++) {
            float fx = ((float)x + 0.5f) * (float)cw / (float)dw - 0.5f;
            if (fx < 0.0f) fx = 0.0f;
            if (fx > (float)(cw - 1)) fx = (float)(cw - 1);
            int x0 = (int)fx;
            int x1 = (x0 + 1 < cw) ? (x0 + 1) : (cw - 1);
            float wx = fx - (float)x0;
            float v0 = (float)row0[x0] * (1.0f - wx) + (float)row0[x1] * wx;
            float v1 = (float)row1[x0] * (1.0f - wx) + (float)row1[x1] * wx;
            int v = (int)lroundf(v0 * (1.0f - wy) + v1 * wy);
            out_row[x] = (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
        }
    }
}

static void box_blur_2d(const float *src, float *tmp, float *dst, int w, int h, int rx, int ry) {
    float inv_x = 1.0f / (float)(2 * rx + 1);
    for (int y = 0; y < h; y++) {
        const float *r = src + y * w;
        float *o = tmp + y * w;
        for (int x = 0; x < w; x++) {
            float sum = 0.0f;
            for (int k = -rx; k <= rx; k++) {
                int xx = x + k;
                if (xx < 0) xx = 0;
                if (xx >= w) xx = w - 1;
                sum += r[xx];
            }
            o[x] = sum * inv_x;
        }
    }
    float inv_y = 1.0f / (float)(2 * ry + 1);
    for (int y = 0; y < h; y++) {
        float *o = dst + y * w;
        for (int x = 0; x < w; x++) {
            float sum = 0.0f;
            for (int k = -ry; k <= ry; k++) {
                int yy = y + k;
                if (yy < 0) yy = 0;
                if (yy >= h) yy = h - 1;
                sum += tmp[yy * w + x];
            }
            o[x] = sum * inv_y;
        }
    }
}

void plate_detect_roi_gray(const uint8_t *gray, int w, int h, plate_roi_t *out_roi) {
    /* Fallback mac dinh neu thieu RAM */
    out_roi->x0 = (int)(w * 0.10f);
    out_roi->y0 = (int)(h * 0.14f);
    out_roi->x1 = (int)(w * 0.90f);
    out_roi->y1 = (int)(h * 0.78f);
    if (!gray || w < 16 || h < 16) return;

    uint8_t *small = (uint8_t *)malloc(DW * DH);
    if (!small) return;
    resize_bilinear_u8(gray, w, h, 0, 0, w, h, small, DW, DH);

    int y_min = (int)(DH * 0.04f);
    int y_max = (int)(DH * 0.82f);
    int x_min = (int)(DW * 0.01f);
    int x_max = (int)(DW * 0.99f);
    int rw = x_max - x_min;
    int rh = y_max - y_min;
    int n_roi = rw * rh;

    float *buf_a = (float *)malloc((size_t)n_roi * sizeof(float));
    float *buf_b = (float *)malloc((size_t)n_roi * sizeof(float));
    float *dark_s = (float *)malloc((size_t)n_roi * sizeof(float));
    float *gx_s = (float *)malloc((size_t)n_roi * sizeof(float));
    float *col_bg = (float *)malloc((size_t)rw * sizeof(float));
    float *col_vals = (float *)malloc((size_t)rh * sizeof(float));

    if (!buf_a || !buf_b || !dark_s || !gx_s || !col_bg || !col_vals) {
        free(small); free(buf_a); free(buf_b); free(dark_s); free(gx_s); free(col_bg); free(col_vals);
        return;
    }

    /* 1. Uoc luong nen sang theo tung cot (percentile 92) de khu bong do ngang */
    for (int x = 0; x < rw; x++) {
        for (int y = 0; y < rh; y++) {
            col_vals[y] = (float)small[(y_min + y) * DW + (x_min + x)];
        }
        col_bg[x] = percentile_f(col_vals, rh, 92.0f);
    }

    /* 2. Darkness map + Weber-normalized horizontal gradient |dx| / max(col_bg, 25) */
    for (int y = 0; y < rh; y++) {
        const uint8_t *r = small + (y_min + y) * DW + x_min;
        for (int x = 0; x < rw; x++) {
            float pix = (float)r[x];
            float d = col_bg[x] - pix;
            buf_a[y * rw + x] = d > 0.0f ? d : 0.0f;
            float prev = (x > 0) ? (float)r[x - 1] : pix;
            float denom = col_bg[x] > 25.0f ? col_bg[x] : 25.0f;
            buf_b[y * rw + x] = fabsf(pix - prev) / denom;
        }
    }

    box_blur_2d(buf_a, gx_s, dark_s, rw, rh, 4, 3);
    /* dung lai buf_a lam tmp cho blur thu 2 */
    box_blur_2d(buf_b, buf_a, gx_s, rw, rh, 5, 3);

    float d_p98 = percentile_f(dark_s, n_roi, 98.0f);
    if (d_p98 < 15.0f) d_p98 = 15.0f;
    float g_p98 = percentile_f(gx_s, n_roi, 98.0f);
    if (g_p98 < 0.08f) g_p98 = 0.08f;

    /* energy = max(0.55 * d_norm, g_norm) luu vao buf_a */
    for (int i = 0; i < n_roi; i++) {
        float dn = 0.55f * (dark_s[i] / d_p98);
        float gn = gx_s[i] / g_p98;
        buf_a[i] = dn > gn ? dn : gn;
    }

    /* 3. Row projection (percentile 75 moi hang) */
    float *row_score = col_vals; /* size >= rh */
    float max_rs = 0.0f;
    for (int y = 0; y < rh; y++) {
        row_score[y] = percentile_f(buf_a + y * rw, rw, 75.0f);
        if (row_score[y] > max_rs) max_rs = row_score[y];
    }
    float r_thr = max_rs * 0.45f;
    if (r_thr < 0.32f) r_thr = 0.32f;

    int best_r0 = -1, best_r1 = -1;
    int cur_r0 = -1, cur_r1 = -1;
    int active_r_cnt = 0;
    for (int y = 0; y < rh; y++) {
        if (row_score[y] >= r_thr) {
            active_r_cnt++;
            if (cur_r0 < 0) {
                cur_r0 = cur_r1 = y;
            } else if (y <= cur_r1 + 6) {
                cur_r1 = y;
            } else {
                if (best_r0 < 0 || (cur_r1 - cur_r0) > (best_r1 - best_r0)) {
                    best_r0 = cur_r0; best_r1 = cur_r1;
                }
                cur_r0 = cur_r1 = y;
            }
        }
    }
    if (cur_r0 >= 0 && (best_r0 < 0 || (cur_r1 - cur_r0) > (best_r1 - best_r0))) {
        best_r0 = cur_r0; best_r1 = cur_r1;
    }

    if (active_r_cnt >= 6 && best_r0 >= 0) {
        /* 4. Column projection (percentile 80 moi cot trong dai doc) */
        int bh = best_r1 - best_r0 + 1;
        float *col_score = col_bg; /* reuse size rw */
        float max_cs = 0.0f;
        for (int x = 0; x < rw; x++) {
            for (int y = 0; y < bh; y++) {
                col_vals[y] = buf_a[(best_r0 + y) * rw + x];
            }
            col_score[x] = percentile_f(col_vals, bh, 80.0f);
            if (col_score[x] > max_cs) max_cs = col_score[x];
        }
        float c_thr = max_cs * 0.25f;
        if (c_thr < 0.18f) c_thr = 0.18f;

        int best_c0 = -1, best_c1 = -1;
        int cur_c0 = -1, cur_c1 = -1;
        int active_c_cnt = 0;
        for (int x = 0; x < rw; x++) {
            if (col_score[x] >= c_thr) {
                active_c_cnt++;
                if (cur_c0 < 0) {
                    cur_c0 = cur_c1 = x;
                } else if (x <= cur_c1 + 8) {
                    cur_c1 = x;
                } else {
                    if (best_c0 < 0 || (cur_c1 - cur_c0) > (best_c1 - best_c0)) {
                        best_c0 = cur_c0; best_c1 = cur_c1;
                    }
                    cur_c0 = cur_c1 = x;
                }
            }
        }
        if (cur_c0 >= 0 && (best_c0 < 0 || (cur_c1 - cur_c0) > (best_c1 - best_c0))) {
            best_c0 = cur_c0; best_c1 = cur_c1;
        }
        if (active_c_cnt < 12 || best_c0 < 0) {
            best_c0 = (int)(rw * 0.08f);
            best_c1 = (int)(rw * 0.92f);
        }

        float sx = (float)w / (float)DW;
        float sy = (float)h / (float)DH;
        int x0 = (int)((float)(x_min + best_c0 - 2) * sx);
        int y0 = (int)((float)(y_min + best_r0 - 2) * sy);
        int x1 = (int)((float)(x_min + best_c1 + 3) * sx);
        int y1 = (int)((float)(y_min + best_r1 + 3) * sy);
        out_roi->x0 = x0 < 0 ? 0 : x0;
        out_roi->y0 = y0 < 0 ? 0 : y0;
        out_roi->x1 = x1 > w ? w : x1;
        out_roi->y1 = y1 > h ? h : y1;
    }

    free(small); free(buf_a); free(buf_b); free(dark_s); free(gx_s); free(col_bg); free(col_vals);
}

bool plate_crop_to_strip(
    const uint8_t *gray,
    int w,
    int h,
    const plate_roi_t *roi,
    uint8_t out_strip[PLATE_STRIP_SIZE]
) {
    int x0 = roi->x0 < 0 ? 0 : roi->x0;
    int y0 = roi->y0 < 0 ? 0 : roi->y0;
    int x1 = roi->x1 > w ? w : roi->x1;
    int y1 = roi->y1 > h ? h : roi->y1;
    int cw = x1 - x0;
    int ch = y1 - y0;
    if (cw < 4 || ch < 4) {
        memset(out_strip, 0, PLATE_STRIP_SIZE);
        return false;
    }

    float aspect = (float)cw / (float)ch;
    bool is_two_line = (aspect < 2.0f);

    if (is_two_line) {
        int y_top_end = (int)lroundf((float)ch * 0.56f);
        if (y_top_end < 1) y_top_end = 1;
        if (y_top_end > ch) y_top_end = ch;
        int y_bot_start = (int)lroundf((float)ch * 0.44f);
        if (y_bot_start < 0) y_bot_start = 0;
        if (y_bot_start >= ch) y_bot_start = ch - 1;
        int bot_h = ch - y_bot_start;

        uint8_t *half_a = (uint8_t *)malloc(PLATE_STRIP_H * (PLATE_STRIP_W / 2));
        uint8_t *half_b = (uint8_t *)malloc(PLATE_STRIP_H * (PLATE_STRIP_W / 2));
        if (!half_a || !half_b) {
            free(half_a); free(half_b);
            resize_bilinear_u8(gray, w, h, x0, y0, cw, ch, out_strip, PLATE_STRIP_W, PLATE_STRIP_H);
        } else {
            resize_bilinear_u8(gray, w, h, x0, y0, cw, y_top_end, half_a, PLATE_STRIP_W / 2, PLATE_STRIP_H);
            resize_bilinear_u8(gray, w, h, x0, y0 + y_bot_start, cw, bot_h, half_b, PLATE_STRIP_W / 2, PLATE_STRIP_H);
            for (int y = 0; y < PLATE_STRIP_H; y++) {
                memcpy(out_strip + y * PLATE_STRIP_W, half_a + y * (PLATE_STRIP_W / 2), PLATE_STRIP_W / 2);
                memcpy(out_strip + y * PLATE_STRIP_W + (PLATE_STRIP_W / 2), half_b + y * (PLATE_STRIP_W / 2), PLATE_STRIP_W / 2);
            }
            free(half_a);
            free(half_b);
        }
    } else {
        resize_bilinear_u8(gray, w, h, x0, y0, cw, ch, out_strip, PLATE_STRIP_W, PLATE_STRIP_H);
    }

    /* Keo tuong phan [p2, p98] -> [0, 255] */
    float lo = (float)percentile_u8(out_strip, PLATE_STRIP_SIZE, 2.0f);
    float hi = (float)percentile_u8(out_strip, PLATE_STRIP_SIZE, 98.0f);
    float span = hi - lo;
    float scale = (span < 12.0f) ? (255.0f / 64.0f) : (255.0f / span);
    for (int i = 0; i < PLATE_STRIP_SIZE; i++) {
        float v = ((float)out_strip[i] - lo) * scale;
        if (v < 0.0f) v = 0.0f;
        if (v > 255.0f) v = 255.0f;
        out_strip[i] = (uint8_t)v;
    }
    return is_two_line;
}

static char to_digit_if_confused(char c) {
    switch (c) {
        case 'O': case 'Q': case 'D': return '0';
        case 'I': case 'L': return '1';
        case 'Z': return '2';
        case 'S': return '5';
        case 'B': return '8';
        default: return c;
    }
}

void plate_vn_postprocess(
    const char *raw_plate,
    float raw_conf,
    char *out_plate,
    size_t out_sz,
    float *out_conf
) {
    if (!raw_plate || !out_plate || out_sz == 0) return;
    size_t len = strlen(raw_plate);
    if (len >= out_sz) len = out_sz - 1;
    memcpy(out_plate, raw_plate, len);
    out_plate[len] = '\0';

    float conf = raw_conf;

    /* 1. Kiem tra do dai hop le (bien so VN: 6..10 ky tu, vd PC3268 .. 60MD101657) */
    if (len < 6 || len > 10) {
        conf *= 0.55f;
    }

    /* 2. Luat vi tri chu/so co ban cho bien dan su VN (bat dau bang 2 chu so tinh + chu cai) */
    if (len >= 6) {
        bool two_letter_prefix = isalpha((unsigned char)out_plate[0]) && isalpha((unsigned char)out_plate[1]);
        if (two_letter_prefix) {
            /* Bien quan doi / chuyen dung (vd PC3268): 4 ky tu cuoi la so */
            for (size_t i = 2; i < len; i++) {
                if (isalpha((unsigned char)out_plate[i])) {
                    out_plate[i] = to_digit_if_confused(out_plate[i]);
                }
            }
        } else if (isdigit((unsigned char)out_plate[0]) || isdigit((unsigned char)out_plate[1])) {
            /* Bien dan su: 2 ky tu dau la ma tinh (so) */
            out_plate[0] = to_digit_if_confused(out_plate[0]);
            out_plate[1] = to_digit_if_confused(out_plate[1]);
            /* Vi tri 2 thuong la chu cai (vd 29A, 30F, 51A); tu vi tri 4 tro di luon la so */
            if (len >= 7) {
                for (size_t i = 4; i < len; i++) {
                    if (isalpha((unsigned char)out_plate[i])) {
                        out_plate[i] = to_digit_if_confused(out_plate[i]);
                    }
                }
            }
        }
    }

    if (out_conf) *out_conf = conf;
}
