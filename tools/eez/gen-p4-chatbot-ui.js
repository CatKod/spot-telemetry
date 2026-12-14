#!/usr/bin/env node
/*
 * Sinh project EEZ Studio cho UI chatbot ESP32-P4 (480x640 doc — Light Theme).
 *
 * Design system: Spot Telemetry Light (Swiss Grid + Soft Daylight Bento)
 *   - Nen sang #F4F7F9, the trang #FFFFFF, vien mảnh #DCE4EC
 *   - Mau nhan thuong hieu Teal #0F766E (dong bo docs/brand/logo.svg)
 *   - Do tuong phan chu >= 14:1 (#0F172A tren #FFFFFF), tuyet doi khong dung dark theme
 *
 * Cach dung:
 *   node tools/eez/gen-p4-chatbot-ui.js
 *   "C:\Users\kimvi\AppData\Local\Programs\eezstudio\EEZ Studio.exe" \
 *       --build-project firmware/esp32-p4-chatbot/ui/design.eez-project
 *
 * Font: dung MONTSERRAT_14 / 16 / 20 built-in cua LVGL (ASCII khong dau).
 */
"use strict";

const fs = require("fs");
const path = require("path");
const crypto = require("crypto");

const uuid = () => crypto.randomUUID();

const LCD_W = 480;
const LCD_H = 640;

/* Spot Telemetry Light Design Tokens */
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
};

const F = {
    xs: "MONTSERRAT_14",
    sm: "MONTSERRAT_14",
    md: "MONTSERRAT_16",
    lg: "MONTSERRAT_20",
};

const FLAGS_BOX =
    "CLICK_FOCUSABLE|GESTURE_BUBBLE|PRESS_LOCK|SCROLLABLE|SCROLL_CHAIN_HOR|" +
    "SCROLL_CHAIN_VER|SCROLL_ELASTIC|SCROLL_MOMENTUM|SCROLL_WITH_ARROW|SNAPPABLE";

const FLAGS_STATIC = "GESTURE_BUBBLE|PRESS_LOCK";

const FLAGS_BTN =
    "PRESS_LOCK|CLICK_FOCUSABLE|GESTURE_BUBBLE|SNAPPABLE|SCROLL_ELASTIC|" +
    "SCROLL_ON_FOCUS|SCROLL_MOMENTUM|SCROLL_CHAIN|SCROLL_WITH_ARROW";

/* ----------------------------------------------------------- style helpers */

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

/* --------------------------------------------------------------- widgets */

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
    o = o || {};
    const w = base("LVGLContainerWidget", o);
    w.groupIndex = 0;
    return w;
}

function lab(text, o) {
    o = o || {};
    const w = base("LVGLLabelWidget", o);
    w.groupIndex = 0;
    w.text = text;
    w.textType = "literal";
    w.longMode = "WRAP";
    w.recolor = false;
    return w;
}

function btn(text, o) {
    o = o || {};
    o.flags = FLAGS_BTN;
    o.clickable = true;
    const w = base("LVGLButtonWidget", o);
    w.groupIndex = 0;
    const bw = o.width || 100;
    const bh = o.height || 40;
    const fh = o.font === F.lg ? 22 : (o.font === F.md ? 18 : 16);
    if (text !== null) {
        w.children = [
            lab(text, {
                left: 0,
                top: Math.max(0, Math.floor((bh - fh) / 2) - 2),
                width: bw,
                height: fh + 4,
                clickable: false,
                localStyles: txt(o.textColor || C.white, o.font || F.md, "CENTER"),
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
    w.max = o.rangeMax !== undefined ? o.rangeMax : 100;
    w.mode = "NORMAL";
    w.value = o.value !== undefined ? o.value : 0;
    w.valueType = "literal";
    w.startValue = 0;
    w.startValueType = "literal";
    return w;
}

function area(o) {
    o = o || {};
    o.flags = FLAGS_BOX;
    const w = base("LVGLTextareaWidget", o);
    w.groupIndex = 0;
    w.text = o.text || "";
    w.textType = "literal";
    w.placeholderText = o.placeholder || "";
    w.placeholderTextType = "literal";
    w.oneLine = true;
    w.password = false;
    w.maxLength = o.maxLength || 0;
    w.acceptedChars = "";
    w.acceptedCharsType = "literal";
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
                speed: 180,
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

/** Thanh tieu de Light Theme: nen trang, vach nhan Teal ben trai, nut pill ben phai. */
function header(pfx, title, subtitle, btnLabel, btnId) {
    return cont({
        left: 0,
        top: 0,
        width: LCD_W,
        height: 72,
        localStyles: sd({
            MAIN: {
                DEFAULT: {
                    bg_color: C.surface,
                    bg_opa: 255,
                    radius: 0,
                    border_width: 1,
                    border_color: C.line,
                    pad_top: 0,
                    pad_bottom: 0,
                    pad_left: 0,
                    pad_right: 0,
                },
            },
        }),
        children: [
            /* Vach nhan thuong hieu Teal ben trai */
            cont({
                left: 16,
                top: 16,
                width: 5,
                height: 40,
                clickable: false,
                localStyles: box(C.brand, 3),
            }),
            id(
                lab(title, {
                    left: 30,
                    top: 13,
                    width: 290,
                    height: 26,
                    localStyles: txt(C.ink, F.lg),
                }),
                pfx + "_title"
            ),
            id(
                lab(subtitle, {
                    left: 30,
                    top: 42,
                    width: 300,
                    height: 18,
                    localStyles: txt(C.muted, F.xs),
                }),
                pfx + "_sub"
            ),
            id(
                btn(btnLabel, {
                    left: LCD_W - 122,
                    top: 18,
                    width: 106,
                    height: 36,
                    font: F.sm,
                    textColor: C.brand,
                    localStyles: sd({
                        MAIN: {
                            DEFAULT: {
                                bg_color: C.brandSoft,
                                bg_opa: 255,
                                radius: 18,
                                border_width: 1,
                                border_color: C.brandBorder,
                                shadow_opa: 0,
                            },
                            PRESSED: {
                                bg_color: C.brand,
                                bg_opa: 255,
                            },
                        },
                    }),
                }),
                btnId
            ),
        ],
    });
}

/* ------------------------------------------------------------- man chat */

function buildChat() {
    const TOP = 82;
    const INPUT_H = 82;
    const LIST_H = LCD_H - INPUT_H - TOP - 10;

    const demo = [
        ["Chao ban. Hoi toi ve cho trong hoac vi tri xe cua ban.", false, 12],
        ["Con bao nhieu cho trong?", true, 84],
        ["Hien con 7/10 cho trong tai bai.", false, 148],
    ].map(function (it) {
        const mine = it[1];
        const bw = 310;
        const bh = 58;
        return id(
            cont({
                left: mine ? LCD_W - 32 - bw : 12,
                top: it[2],
                width: bw,
                height: bh,
                localStyles: sd({
                    MAIN: {
                        DEFAULT: {
                            bg_color: mine ? C.brand : C.surface,
                            bg_opa: 255,
                            radius: 14,
                            border_width: mine ? 0 : 1,
                            border_color: C.line,
                            pad_top: 10,
                            pad_bottom: 10,
                            pad_left: 14,
                            pad_right: 14,
                        },
                    },
                }),
                children: [
                    lab(it[0], {
                        left: 0,
                        top: 0,
                        width: bw - 28,
                        height: bh - 20,
                        localStyles: txt(mine ? C.white : C.ink, F.sm),
                    }),
                ],
            }),
            "bubble_" + it[2]
        );
    });

    return page(
        "chat",
        [
            header("chat", "Tro ly do xe", "UART: San sang  |  10/10 cho", "Bai do", "nav_slots"),
            id(
                cont({
                    left: 12,
                    top: TOP,
                    width: LCD_W - 24,
                    height: LIST_H,
                    flags: FLAGS_BOX,
                    localStyles: box(C.bg, 12),
                    children: demo,
                }),
                "chat_list"
            ),
            /* Thanh nhap lieu day man: nen trang sach, vien tren nhe */
            cont({
                left: 0,
                top: LCD_H - INPUT_H,
                width: LCD_W,
                height: INPUT_H,
                localStyles: sd({
                    MAIN: {
                        DEFAULT: {
                            bg_color: C.surface,
                            bg_opa: 255,
                            radius: 0,
                            border_width: 1,
                            border_color: C.line,
                            pad_top: 14,
                            pad_bottom: 14,
                            pad_left: 16,
                            pad_right: 16,
                        },
                    },
                }),
                children: [
                    id(
                        area({
                            left: 0,
                            top: 0,
                            width: LCD_W - 32 - 96,
                            height: 52,
                            placeholder: "Hoi tro ly do xe...",
                            maxLength: 60,
                            localStyles: sd({
                                MAIN: {
                                    DEFAULT: {
                                        bg_color: C.surfaceSoft,
                                        bg_opa: 255,
                                        radius: 12,
                                        border_width: 1,
                                        border_color: C.line,
                                        text_color: C.ink,
                                        text_font: F.md,
                                        pad_top: 12,
                                        pad_bottom: 10,
                                        pad_left: 14,
                                        pad_right: 14,
                                    },
                                },
                            }),
                        }),
                        "chat_input"
                    ),
                    id(
                        btn("Gui", {
                            left: LCD_W - 32 - 86,
                            top: 0,
                            width: 86,
                            height: 52,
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
                        "btn_send"
                    ),
                ],
            }),
        ],
        [navAction("slots")]
    );
}

/* ---------------------------------------------------------- man bai do */

function buildSlots() {
    const SUMMARY_TOP = 88;
    const GRID_TOP = 186;
    const CW = 82;
    const CH = 96;
    const GAP = 9;
    const LEFT = 17;

    const cells = [];
    for (let i = 0; i < 10; i++) {
        const col = i % 5;
        const row = Math.floor(i / 5);
        const numStr = i < 9 ? "0" + (i + 1) : String(i + 1);
        cells.push(
            id(
                cont({
                    left: LEFT + col * (CW + GAP),
                    top: GRID_TOP + row * (CH + GAP),
                    width: CW,
                    height: CH,
                    localStyles: box(C.freeBg, 14, C.freeBorder, 2),
                    children: [
                        lab(numStr, {
                            left: 0,
                            top: 16,
                            width: CW,
                            height: 28,
                            localStyles: txt(C.ink, F.lg, "CENTER"),
                        }),
                        lab("trong", {
                            left: 0,
                            top: 54,
                            width: CW,
                            height: 20,
                            localStyles: txt(C.freeText, F.xs, "CENTER"),
                        }),
                    ],
                }),
                "slot_" + (i + 1)
            )
        );
    }

    const recentTop = GRID_TOP + 2 * CH + GAP + 22;

    return page(
        "slots",
        [
            header("slots", "Ban do bai do", "Cho trong: 10/10", "Chat", "nav_chat"),
            /* The tong quan KPI sang + thanh tien do */
            cont({
                left: 16,
                top: SUMMARY_TOP,
                width: LCD_W - 32,
                height: 82,
                localStyles: box(C.surface, 14, C.line, 1),
                children: [
                    lab("TRANG THAI 10 O DO", {
                        left: 16,
                        top: 12,
                        width: 220,
                        height: 18,
                        localStyles: txt(C.muted, F.xs),
                    }),
                    /* Chu thich Xanh = Trong, Do = Co xe */
                    cont({ left: 266, top: 14, width: 12, height: 12, localStyles: box(C.freeBorder, 6) }),
                    lab("Trong", { left: 284, top: 11, width: 54, height: 18, localStyles: txt(C.freeText, F.xs) }),
                    cont({ left: 348, top: 14, width: 12, height: 12, localStyles: box(C.busyBorder, 6) }),
                    lab("Co xe", { left: 366, top: 11, width: 64, height: 18, localStyles: txt(C.busyText, F.xs) }),
                    id(
                        bar({
                            left: 16,
                            top: 46,
                            width: LCD_W - 64,
                            height: 16,
                            rangeMin: 0,
                            rangeMax: 10,
                            value: 3,
                            localStyles: sd({
                                MAIN: { DEFAULT: { bg_color: C.surfaceSoft, bg_opa: 255, radius: 8 } },
                                INDICATOR: { DEFAULT: { bg_color: C.brand, bg_opa: 255, radius: 8 } },
                            }),
                        }),
                        "slots_bar"
                    ),
                ],
            }),
        ]
            .concat(cells)
            .concat([
                cont({
                    left: 16,
                    top: recentTop,
                    width: LCD_W - 32,
                    height: 186,
                    localStyles: box(C.surface, 14, C.line, 1),
                    children: [
                        id(
                            lab("SU KIEN CONG GAN NHAT", {
                                left: 16,
                                top: 14,
                                width: 260,
                                height: 18,
                                localStyles: txt(C.muted, F.xs),
                            }),
                            "recent_title"
                        ),
                        cont({ left: 16, top: 40, width: LCD_W - 64, height: 1, localStyles: box(C.line, 0) }),
                        id(
                            lab("--", { left: 16, top: 52, width: LCD_W - 64, height: 28, localStyles: txt(C.ink, F.md) }),
                            "recent_1"
                        ),
                        id(
                            lab("--", { left: 16, top: 94, width: LCD_W - 64, height: 28, localStyles: txt(C.ink, F.md) }),
                            "recent_2"
                        ),
                        id(
                            lab("--", { left: 16, top: 136, width: LCD_W - 64, height: 28, localStyles: txt(C.ink, F.md) }),
                            "recent_3"
                        ),
                    ],
                }),
            ]),
        [navAction("chat")]
    );
}

/* --------------------------------------------------------- man cai dat */

function settingsRow(top, name, value, rid) {
    return cont({
        left: 16,
        top: top,
        width: LCD_W - 32,
        height: 60,
        localStyles: box(C.surface, 12, C.line, 1),
        children: [
            lab(name, { left: 16, top: 19, width: 210, height: 22, localStyles: txt(C.ink, F.md) }),
            id(
                lab(value, {
                    left: 230,
                    top: 19,
                    width: LCD_W - 32 - 246,
                    height: 22,
                    localStyles: txt(C.brand, F.md, "RIGHT"),
                }),
                rid
            ),
        ],
    });
}

function buildSettings() {
    return page(
        "settings",
        [
            header("set", "Cai dat he thong", "ESP32-P4 rev 1.0  |  MIPI 2.8\"", "Chat", "nav_chat_settings"),
            settingsRow(92, "Ket noi UART S3", "115200 8N1", "set_uart"),
            settingsRow(164, "Tong so o do", "10", "set_slots"),
            settingsRow(236, "The nho MicroSD", "--", "set_sd"),
            settingsRow(308, "Mo hinh LLM", "Needle2 (13.7 MB)", "set_model"),
            settingsRow(380, "Phien ban UI", "2.0 Light", "set_version"),
        ],
        [navAction("chat")]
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
                description: "UI chatbot do xe Spot Telemetry (Light Theme) cho ESP32-P4, panel 480x640 doc",
                image: "",
                keywords: "esp32-p4 chatbot lvgl light",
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
        userPages: [buildChat(), buildSlots(), buildSettings()],
        userWidgets: [],
        fonts: [],
        bitmaps: [],
        colors: [],
        themes: [{ objID: uuid(), name: "default", colors: [C.ink, C.bg] }],
    };
}

const templates = JSON.parse(fs.readFileSync(path.join(__dirname, "build-templates.json"), "utf8"));
const outDir = path.resolve(__dirname, "..", "..", "firmware", "esp32-p4-chatbot", "ui");
const outFile = path.join(outDir, "design.eez-project");

const project = buildProject();
project.themesVersion = 1;

fs.mkdirSync(outDir, { recursive: true });
fs.writeFileSync(outFile, JSON.stringify(project, null, 2) + "\n", "utf8");

const kb = (fs.statSync(outFile).size / 1024).toFixed(1);
console.log("wrote " + outFile + " (" + kb + " KB)");
console.log("pages: " + project.userPages.map(function (p) { return p.name; }).join(", "));
