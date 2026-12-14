#!/usr/bin/env node
/*
 * Sinh project EEZ Studio cho man hinh 3.5" TFT ST7796U cua STM32H723ZGT6
 * (320x480 doc — Spot Telemetry Light Theme).
 *
 * Kich thuoc khop 100% voi `firmware/stm32h7/Core/Inc/tft_st7796.h`:
 *   TFT_W = 320, TFT_H = 480 (MADCTL = 0x48, RGB565 16-bit).
 *
 * Cach dung:
 *   node tools/eez/gen-h7-tft-ui.js
 *   "C:\Users\kimvi\AppData\Local\Programs\eezstudio\EEZ Studio.exe" \
 *       --build-project firmware/stm32h7/ui/design.eez-project
 */
"use strict";

const fs = require("fs");
const path = require("path");
const crypto = require("crypto");

const uuid = () => crypto.randomUUID();

const LCD_W = 320;
const LCD_H = 480;

/* Spot Telemetry Light Design Tokens (dong bo voi ESP32-P4 & docs/brand/logo.svg) */
const C = {
    bg: "#f4f7f9",
    surface: "#ffffff",
    surfaceSoft: "#eef2f6",
    brand: "#0f766e",
    brandDark: "#115e59",
    brandSoft: "#e6f4f1",
    brandBorder: "#99ddd1",
    freeBg: "#ecfdf5",
    freeBorder: "#10b981",
    freeText: "#065f46",
    busyBg: "#fef2f2",
    busyBorder: "#ef4444",
    busyText: "#991b1b",
    ink: "#0f172a",
    muted: "#64748b",
    white: "#ffffff",
    line: "#dce4ec",
    /*
     * Track cua thanh tien trinh — dam hon `line` mot bac.
     *
     * Panel ST7796 module nay co gamma khac datasheet: `line` (#dce4ec) tren
     * nen `surface` (#ffffff) chenh lech chi ~8% do sang, tren panel that gan
     * nhu khong thay ranh. `track` (#cbd5e1) chenh ~20% — du de thay ranh
     * nhung van khong la "dai xam dam" nhu ban dung `surfaceSoft` truoc day.
     */
    track: "#cbd5e1",
};

/*
 * Font tieng Viet co dau — GIU NGUYEN TEN `MONTSERRAT_*`.
 *
 * Font Montserrat built-in cua LVGL duoc compile voi `-r 0x20-0x7F` (ASCII
 * only) nen KHONG co dau. File TTF goc thi CO (da kiem tra bang doc bang
 * cmap: U+1ED5 o, U+1EB5 a, U+1EC7 e, U+0110 D deu co) — chi la range luc
 * compile thieu.
 *
 * `firmware/stm32h7/ui/src/fonts/lv_font_montserrat_{14,16,20}.c` duoc sinh
 * boi `D:\Temp\lvfontgen\gen-fonts.cmd` voi range tron tieng Viet, va DINH
 * NGHIA DUNG TEN SYMBOL `lv_font_montserrat_XX`. CMakeLists loai cac file
 * glyph built-in cua LVGL va them 3 file nay vao build.
 *
 * Vi sao giu ten: `screens.c` (output EEZ) tham chieu truc tiep
 * `&lv_font_montserrat_16`. Doi ten font o day se lam lech voi screens.c
 * moi lan EEZ export lai.
 */
const F = {
    sm: "MONTSERRAT_14",
    md: "MONTSERRAT_16",
    lg: "MONTSERRAT_20",
};

const FLAGS_STATIC = "GESTURE_BUBBLE|PRESS_LOCK";
const FLAGS_BTN =
    "PRESS_LOCK|CLICK_FOCUSABLE|GESTURE_BUBBLE|SNAPPABLE|SCROLL_ELASTIC|" +
    "SCROLL_ON_FOCUS|SCROLL_MOMENTUM|SCROLL_CHAIN|SCROLL_WITH_ARROW";

function sd(parts) {
    const definition = {};
    for (const p of Object.keys(parts)) {
        definition[p] = {};
        for (const s of Object.keys(parts[p])) definition[p][s] = parts[p][s];
    }
    return { objID: uuid(), definition };
}

function box(bg, radius, borderColor, borderWidth) {
    return sd({
        MAIN: {
            DEFAULT: {
                bg_color: bg,
                bg_opa: 255,
                radius: radius || 0,
                border_width: borderColor ? (borderWidth || 1) : 0,
                border_color: borderColor || C.line,
                pad_top: 0,
                pad_bottom: 0,
                pad_left: 0,
                pad_right: 0,
            },
        },
    });
}

function txt(color, font, align) {
    const def = { text_color: color, text_font: font };
    if (align) def.text_align = align;
    return sd({ MAIN: { DEFAULT: def } });
}

function base(type, o) {
    o = o || {};
    return {
        objID: uuid(),
        type: type,
        left: o.left || 0,
        top: o.top || 0,
        width: o.width || 100,
        height: o.height || 40,
        customInputs: [],
        customOutputs: [],
        style: {
            objID: uuid(),
            useStyle: "default",
            conditionalStyles: [],
            childStyles: [],
        },
        timeline: [],
        eventHandlers: [],
        leftUnit: "px",
        topUnit: "px",
        widthUnit: "px",
        heightUnit: "px",
        children: o.children || [],
        widgetFlags: o.flags || FLAGS_STATIC,
        hiddenFlagType: "literal",
        clickableFlag: o.clickable === undefined ? true : o.clickable,
        clickableFlagType: "literal",
        checkedStateType: "literal",
        disabledStateType: "literal",
        states: "",
        localStyles: o.localStyles || { objID: uuid() },
    };
}

function id(w, name) {
    if (name) w.identifier = name;
    return w;
}

function cont(o) {
    const w = base("LVGLContainerWidget", o || {});
    w.groupIndex = 0;
    return w;
}

function lab(text, o) {
    const w = base("LVGLLabelWidget", o || {});
    w.groupIndex = 0;
    w.text = text;
    w.textType = "literal";
    w.longMode = "WRAP";
    w.recolor = false;
    return w;
}

/*
 * line_height THAT cua 3 font tieng Viet da sinh (ui/src/fonts/*.c).
 *
 * KHONG dung so cua Montserrat built-in cua LVGL. Font TTF ta sinh ra co
 * dong cao hon vi phai chua dau mu (O-horn, A-breve...) va vi range da mo
 * rong de co U+01A0 "Ơ" / U+01B0 "ư":
 *
 *   built-in Montserrat 14/16/20 -> line_height 16/19/24
 *   font TTF tieng Viet (range 0x100-0x1FF) -> line_height 20/24/28
 *
 * Ba so nay DOC TRUC TIEP tu `.line_height` trong
 * `ui/src/fonts/lv_font_montserrat_*.c`. Moi lan sinh lai font phai doc lai
 * va sua o day — lech mot vai px la du de chu tut hoac bi cat descender.
 *
 * Ban cu lay `fh = 16` cho F.sm roi dat label `top = floor((32-16)/2)-2 = 6`
 * va `height = 20`. Voi line_height that 20, day chu roi vao 6+20 = 26 trong
 * nut cao 32 -> chu tut sat day nut. Do chinh la loi "chu Cong bi tut".
 */
const LINE_H = { sm: 20, md: 24, lg: 28 };

function btn(text, o) {
    o = o || {};
    o.flags = FLAGS_BTN;
    o.clickable = true;
    const w = base("LVGLButtonWidget", o);
    w.groupIndex = 0;
    const bw = o.width || 100;
    const bh = o.height || 40;
    const font = o.font || F.sm;
    const lh = font === F.lg ? LINE_H.lg : (font === F.md ? LINE_H.md : LINE_H.sm);
    if (text !== null) {
        /*
         * Can giua doc — CO BU CHINH QUANG HOC (optical correction).
         *
         * Can giua theo hop (bh - lh)/2 chi dung khi glyph lap day chieu cao
         * line box. Font tieng Viet ta sinh ra co `.base_line` lon (4 px voi
         * co 14), nghia la baseline nam o y = lh - 4 = 16 trong hop cao 20:
         * phan TREN baseline la 16 px (chua du dau mu chong: O-horn, A-breve,
         * dau huyen/sac), phan DUOI baseline chi 4 px.
         *
         * Vi khoi glyph nam lech LEN trong hop, can giua hop se lam mat thuong
         * thay chu bi day xuong duoi. Tru bot 1 px de bu, va height = lh + 2
         * de chan tren/duoi deu con cho ma khong cat descender cua "g".
         *
         * Day la ly do that cua loi "chu Cong bi tut xuong day nut": ban cu
         * dung height = lh + 1 va khong tru bu quang hoc.
         */
        const top = Math.max(0, Math.floor((bh - lh) / 2) - 1);
        w.children = [
            lab(text, {
                left: 0,
                top: top,
                width: bw,
                height: lh + 2,
                clickable: false,
                /* pad 0: theme button mac dinh co pad, label long trong se bi
                 * day xuong them vai px. */
                localStyles: sd({
                    MAIN: {
                        DEFAULT: {
                            text_color: o.textColor || C.white,
                            text_font: font,
                            text_align: "CENTER",
                            pad_top: 0,
                            pad_bottom: 0,
                            pad_left: 0,
                            pad_right: 0,
                        },
                    },
                }),
            }),
        ];
    }
    return w;
}

function bar(o) {
    o = o || {};
    const w = base("LVGLBarWidget", o);
    w.groupIndex = 0;
    w.min = o.rangeMin !== undefined ? o.rangeMin : 0;
    w.max = o.rangeMax !== undefined ? o.rangeMax : 10;
    w.mode = "NORMAL";
    w.value = o.value !== undefined ? o.value : 0;
    w.valueType = "literal";
    w.startValue = 0;
    w.startValueType = "literal";
    return w;
}

function navAction(screen) {
    return {
        objID: uuid(),
        type: "LVGLActionComponent",
        left: 0,
        top: 0,
        width: 1,
        height: 1,
        customInputs: [],
        customOutputs: [],
        actions: [
            {
                objID: uuid(),
                action: "changeScreen",
                screen: screen,
                screenType: "literal",
                fadeMode: "FADE_IN",
                fadeModeType: "literal",
                speed: 150,
                speedType: "literal",
                delay: 0,
                delayType: "literal",
                useStack: true,
                useStackType: "literal",
            },
        ],
    };
}

function page(name, children, actions) {
    const scr = base("LVGLScreenWidget", {
        width: LCD_W,
        height: LCD_H,
        children: children,
        flags: FLAGS_STATIC,
        localStyles: box(C.bg, 0),
    });
    scr.label = name;
    return {
        objID: uuid(),
        components: [scr].concat(actions || []),
        connectionLines: [],
        localVariables: [],
        name: name,
        left: 0,
        top: 0,
        width: LCD_W,
        height: LCD_H,
    };
}

function topHeader(titleId, title, subId, subtitle, btnLabel, btnId) {
    return cont({
        left: 0,
        top: 0,
        width: LCD_W,
        height: 58,
        localStyles: box(C.surface, 0, C.line, 1),
        children: [
            cont({ left: 12, top: 12, width: 4, height: 34, clickable: false, localStyles: box(C.brand, 2) }),
            id(lab(title, { left: 24, top: 10, width: 204, height: 22, localStyles: txt(C.ink, F.md) }), titleId),
            id(lab(subtitle, { left: 24, top: 34, width: 204, height: 16, localStyles: txt(C.muted, F.sm) }), subId),
            id(
                btn(btnLabel, {
                    left: LCD_W - 84,
                    top: 13,
                    width: 72,
                    height: 32,
                    font: F.sm,
                    textColor: C.brand,
                    localStyles: sd({
                        MAIN: {
                            DEFAULT: {
                                bg_color: C.brandSoft,
                                bg_opa: 255,
                                radius: 16,
                                border_width: 1,
                                border_color: C.brandBorder,
                                shadow_opa: 0,
                                /*
                                 * Padding cua LVGLButtonWidget (theme default
                                 * dat pad_top/bottom bang nua line height) la
                                 * thu hai day chu xuong. Dat 0 de `top` tinh
                                 * trong `btn()` la toa do tuyet doi.
                                 */
                                pad_top: 0,
                                pad_bottom: 0,
                                pad_left: 0,
                                pad_right: 0,
                            },
                            PRESSED: { bg_color: C.brand, bg_opa: 255 },
                        },
                    }),
                }),
                btnId
            ),
        ],
    });
}

/* ----------------------------------------------------- Screen 1: Dashboard */

function buildDashboard() {
    const GRID_TOP = 188;
    const CW = 54;
    const CH = 82;
    const GAP = 6;
    const LEFT = 13;

    const cells = [];
    for (let i = 0; i < 10; i++) {
        const col = i % 5;
        const row = Math.floor(i / 5);
        const num = i < 9 ? "0" + (i + 1) : String(i + 1);
        /*
         * KHONG co trang thai "demo busy" nao o day.
         *
         * Ban cu dat `demoBusy = i === 1 || i === 2 || i === 6 || i === 7`
         * de xem truoc luc thiet ke. Nhung EEZ export gia tri do THANH CODE
         * THAT: 4 o 02/03/07/08 sinh ra voi vien do + nen hong + chu "Có xe"
         * ngay tu frame dau tien. Luc do `app.c` chua kip chay `redraw_if_changed()`
         * nen man hinh hien "10 / 10" + ca 10 o "Trống" nhung 4 o van do —
         * dung hien tuong lech trang thai da bao.
         *
         * Tat ca 10 o deu sinh ra o trang thai TRONG. Trang thai that do
         * `app.c` gan tu mask 10 cam bien IR qua `update_slot()`.
         */
        cells.push(
            id(
                cont({
                    left: LEFT + col * (CW + GAP),
                    top: GRID_TOP + row * (CH + GAP),
                    width: CW,
                    height: CH,
                    localStyles: box(C.freeBg, 10, C.freeBorder, 2),
                    children: [
                        lab(num, {
                            left: 0,
                            top: 14,
                            width: CW,
                            height: 24,
                            localStyles: txt(C.ink, F.md, "CENTER"),
                        }),
                        lab("Trống", {
                            left: 0,
                            top: 46,
                            width: CW,
                            /* height >= line_height 19 cua font 14, neu khong
                             * dau huyen cua "Trống" bi cat. */
                            height: 20,
                            localStyles: txt(C.freeText, F.sm, "CENTER"),
                        }),
                    ],
                }),
                "h7_slot_" + (i + 1)
            )
        );
    }

    return page(
        "dashboard",
        [
            topHeader("h7_title", "SPOT TELEMETRY", "h7_sub", "S3: ONLINE | 10 Ổ", "Cổng", "btn_gate_view"),
            /* The KPI cho trong + trang thai cong + thanh lap day */
            cont({
                left: 12,
                top: 68,
                width: 296,
                height: 86,
                localStyles: box(C.surface, 12, C.line, 1),
                children: [
                    lab("CHỖ TRỐNG", { left: 14, top: 10, width: 120, height: 16, localStyles: txt(C.muted, F.sm) }),
                    id(
                        lab("10 / 10", { left: 14, top: 28, width: 120, height: 26, localStyles: txt(C.brand, F.lg) }),
                        "h7_free_num"
                    ),
                    id(
                        cont({
                            left: 160,
                            top: 14,
                            width: 122,
                            height: 30,
                            /*
                             * Badge trang thai cong.
                             *
                             * Tuong phan: chu `brand` (#0f766e) tren nen
                             * `brandSoft` (#e6f4f1) chi chenh ~3.8:1 — du cho
                             * WCAG AA voi chu lon nhung tren panel ST7796
                             * (gamma khac datasheet, goc nhin hep) chu mo di
                             * ro ret. Doi sang `brandDark` (#115e59) tren nen
                             * trang `surface`: chenh ~9.4:1, va vien dam hon
                             * de tach badge khoi the trang.
                             */
                            localStyles: box(C.surface, 15, C.brand, 1),
                            children: [
                                id(
                                    lab("CỔNG: ĐÓNG", {
                                        left: 0,
                                        /*
                                         * `top` = (30 - 20) / 2 - 1 = 4.
                                         *
                                         * Tru 1 px bu quang hoc: font co
                                         * `.base_line = 4` nen khoi glyph nam
                                         * lech LEN trong hop 20 px; can giua
                                         * hop se lam chu trong tut xuong.
                                         * height = lh + 2 = 22 de khong cat
                                         * chan tren cua dau mu (Ổ) lan chan
                                         * duoi cua descender.
                                         */
                                        top: 4,
                                        width: 122,
                                        height: 22,
                                        localStyles: txt(C.brandDark, F.sm, "CENTER"),
                                    }),
                                    "h7_gate_lbl"
                                ),
                            ],
                        }),
                        "h7_gate_badge"
                    ),
                    id(
                        bar({
                            left: 14,
                            top: 62,
                            width: 268,
                            height: 14,
                            rangeMin: 0,
                            rangeMax: 10,
                            value: 0,
                            /*
                             * Tuong phan tren panel ST7796 that.
                             *
                             * Panel nay co gamma khac datasheet: tren nen the
                             * trang, `line` (#dce4ec) chenh co ~8% do sang —
                             * gan nhu tang hinh. Doi track sang `track`
                             * (#cbd5e1, chenh ~20%) de ranh thay duoc ma
                             * khong thanh "dai xam dam".
                             *
                             * Phan lap giu `brandDark` (#115e59): chenh ~7.8:1
                             * voi track — dam, ro, khong bi hoa trang duoi anh
                             * sang man hinh.
                             *
                             * Border doi tu `brandBorder` (xanh nhat, chin voi
                             * track) sang `muted` de bao duong bao track ro
                             * rang hon nua. Chieu cao 14 px.
                             */
                            localStyles: sd({
                                MAIN: {
                                    DEFAULT: {
                                        bg_color: C.track,
                                        bg_opa: 255,
                                        radius: 7,
                                        border_width: 1,
                                        border_color: C.muted,
                                    },
                                },
                                INDICATOR: {
                                    DEFAULT: { bg_color: C.brandDark, bg_opa: 255, radius: 7 },
                                },
                            }),
                        }),
                        "h7_occ_bar"
                    ),
                ],
            }),
            /* Tieu de luoi + chu thich mau */
            lab("SƠ ĐỒ 10 Ổ ĐỖ", { left: 12, top: 164, width: 140, height: 16, localStyles: txt(C.muted, F.sm) }),
            cont({ left: 180, top: 167, width: 10, height: 10, localStyles: box(C.freeBorder, 5) }),
            lab("Trống", { left: 194, top: 164, width: 48, height: 16, localStyles: txt(C.freeText, F.sm) }),
            cont({ left: 248, top: 167, width: 10, height: 10, localStyles: box(C.busyBorder, 5) }),
            lab("Có xe", { left: 262, top: 164, width: 50, height: 16, localStyles: txt(C.busyText, F.sm) }),
        ]
            .concat(cells)
            .concat([
                /* The thong bao cong & bien so truc tiep o day man */
                cont({
                    left: 12,
                    top: 372,
                    width: 296,
                    height: 96,
                    localStyles: box(C.surface, 12, C.line, 1),
                    children: [
                        id(
                            cont({ left: 12, top: 14, width: 5, height: 68, localStyles: box(C.freeBorder, 3) }),
                            "h7_msg_strip"
                        ),
                        id(
                            lab("CỔNG RA/VÀO - SẴN SÀNG", {
                                left: 26,
                                top: 12,
                                width: 256,
                                height: 18,
                                localStyles: txt(C.muted, F.sm),
                            }),
                            "h7_msg_title"
                        ),
                        id(
                            lab("WELCOME 30M-4253", {
                                left: 26,
                                top: 36,
                                width: 256,
                                height: 26,
                                localStyles: txt(C.freeText, F.lg),
                            }),
                            "h7_msg_plate"
                        ),
                        id(
                            lab("Quét thẻ RFID để vào/ra bãi", {
                                left: 26,
                                top: 68,
                                width: 256,
                                height: 18,
                                localStyles: txt(C.muted, F.sm),
                            }),
                            "h7_msg_hint"
                        ),
                    ],
                }),
            ]),
        [navAction("gate_detail")]
    );
}

/* --------------------------------------------------- Screen 2: Gate Detail */

function infoRow(top, label, valText, valId) {
    return cont({
        left: 12,
        top: top,
        width: 296,
        height: 48,
        localStyles: box(C.surface, 10, C.line, 1),
        children: [
            lab(label, { left: 14, top: 15, width: 132, height: 18, localStyles: txt(C.muted, F.sm) }),
            id(
                lab(valText, {
                    left: 150,
                    top: 14,
                    width: 132,
                    height: 20,
                    localStyles: txt(C.ink, F.md, "RIGHT"),
                }),
                valId
            ),
        ],
    });
}

function buildGateDetail() {
    return page(
        "gate_detail",
        [
            topHeader("h7_det_title", "CHI TIẾT CỔNG", "h7_det_sub", "STM32H7 + RC522", "Quay lại", "btn_back_dash"),
            /* Hero card bien so & ket qua OCR */
            id(
                cont({
                    left: 12,
                    top: 70,
                    width: 296,
                    height: 112,
                    localStyles: box(C.freeBg, 14, C.freeBorder, 2),
                    children: [
                        id(
                            lab("XÁC THỰC HỢP LỆ", {
                                left: 12,
                                top: 14,
                                width: 272,
                                height: 18,
                                localStyles: txt(C.freeText, F.sm, "CENTER"),
                            }),
                            "h7_detail_state"
                        ),
                        id(
                            lab("30M-4253", {
                                left: 12,
                                top: 42,
                                width: 272,
                                height: 28,
                                localStyles: txt(C.ink, F.lg, "CENTER"),
                            }),
                            "h7_detail_plate"
                        ),
                        id(
                            lab("OCR: 99.6%  |  Flash: Không", {
                                left: 12,
                                top: 78,
                                width: 272,
                                height: 18,
                                localStyles: txt(C.freeText, F.sm, "CENTER"),
                            }),
                            "h7_detail_conf"
                        ),
                    ],
                }),
                "h7_detail_banner"
            ),
            infoRow(196, "Mã thẻ RFID", "A1B2C3D4", "h7_detail_rfid"),
            infoRow(254, "Servo thanh chắn", "ĐÓNG (0 độ)", "h7_detail_servo"),
            infoRow(312, "Hướng di chuyển", "XE VÀO (IN)", "h7_detail_dir"),
            /* Nut dieu khien cam ung CTP lon o day man */
            id(
                btn("MỞ CỔNG", {
                    left: 12,
                    top: 394,
                    width: 142,
                    height: 64,
                    font: F.md,
                    textColor: C.white,
                    localStyles: sd({
                        MAIN: {
                            DEFAULT: {
                                bg_color: C.brand,
                                bg_opa: 255,
                                radius: 12,
                                border_width: 0,
                                shadow_opa: 0,
                            },
                            PRESSED: { bg_color: C.brandDark, bg_opa: 255 },
                        },
                    }),
                }),
                "btn_open_servo"
            ),
            id(
                btn("ĐÓNG CỔNG", {
                    left: 166,
                    top: 394,
                    width: 142,
                    height: 64,
                    font: F.md,
                    textColor: C.busyText,
                    localStyles: sd({
                        MAIN: {
                            DEFAULT: {
                                bg_color: C.busyBg,
                                bg_opa: 255,
                                radius: 12,
                                border_width: 2,
                                border_color: C.busyBorder,
                                shadow_opa: 0,
                            },
                            PRESSED: { bg_color: C.busyBorder, bg_opa: 255 },
                        },
                    }),
                }),
                "btn_close_servo"
            ),
        ],
        [navAction("dashboard")]
    );
}

/* ------------------------------------------------------------- render */

function buildProject() {
    return {
        lvglStyles: { objID: uuid(), styles: [], defaultStyles: {} },
        lvglGroups: { objID: uuid(), groups: [] },
        objID: uuid(),
        settings: {
            objID: uuid(),
            general: {
                objID: uuid(),
                projectVersion: "v3",
                projectType: "lvgl",
                lvglVersion: "9.2.2",
                extensions: [],
                imports: [],
                flowSupport: false,
                displayWidth: LCD_W,
                displayHeight: LCD_H,
                colorBpp: "16",
                colorFormat: "BGR",
                darkTheme: false,
                description: "UI man hinh cong 3.5 inch TFT ST7796U (Light Theme) cho STM32H723ZGT6, 320x480 doc",
                image: "",
                keywords: "stm32h7 tft st7796 lvgl light",
                resourceFiles: [],
            },
            build: {
                objID: uuid(),
                configurations: templates.configurations,
                files: templates.files,
                destinationFolder: "src/ui",
                lvglInclude: "lvgl.h",
                generateSourceCodeForEezFramework: false,
                compressFlowDefinition: false,
                executionQueueSize: 1000,
                expressionEvaluatorStackSize: 20,
                separateFolderForImagesAndFonts: false,
                imageExportMode: "source",
                fontExportMode: "source",
                fileSystemPath: "",
                screensLifetimeSupport: false,
                useDockerDesktop: false,
            },
        },
        variables: { objID: uuid(), globalVariables: [], structures: [], enums: [] },
        actions: [],
        userPages: [buildDashboard(), buildGateDetail()],
        userWidgets: [],
        fonts: [],
        bitmaps: [],
        colors: [],
        themes: [{ objID: uuid(), name: "default", colors: [C.ink, C.bg] }],
    };
}

const templates = JSON.parse(fs.readFileSync(path.join(__dirname, "build-templates.json"), "utf8"));
const uiFile = templates.files.find(function (f) { return f.fileName === "ui.c"; });
if (uiFile && typeof uiFile.template === "string") {
    uiFile.template = uiFile.template
        .replace(/SCREEN_ID_CHAT/g, "SCREEN_ID_DASHBOARD")
        .replace(/SCREEN_ID_MAIN/g, "SCREEN_ID_DASHBOARD");
}
const outDir = path.resolve(__dirname, "..", "..", "firmware", "stm32h7", "ui");
const outFile = path.join(outDir, "design.eez-project");

const project = buildProject();
project.themesVersion = 1;

fs.mkdirSync(outDir, { recursive: true });
fs.writeFileSync(outFile, JSON.stringify(project, null, 2) + "\n", "utf8");

const kb = (fs.statSync(outFile).size / 1024).toFixed(1);
console.log("wrote " + outFile + " (" + kb + " KB)");
console.log("pages: " + project.userPages.map(function (p) { return p.name; }).join(", "));
