#!/usr/bin/env node
/*
 * Sinh project EEZ Studio cho UI chatbot ESP32-P4 (480x640 doc).
 *
 * Vi sao sinh bang script thay vi ve tay: file .eez-project la JSON, review
 * duoc trong git, doi kich thuoc / so o do la sua mot hang so.
 *
 * Cach dung:
 *   node tools/eez/gen-p4-chatbot-ui.js
 *   "C:\Users\kimvi\AppData\Local\Programs\eezstudio\EEZ Studio.exe" \
 *       --build-project firmware/esp32-p4-chatbot/ui/design.eez-project
 *
 * Font: dung MONTSERRAT_* built-in cua LVGL (khong co glyph tieng Viet co dau,
 * nen moi chuoi phai la ASCII khong dau).
 */
"use strict";

const fs = require("fs");
const path = require("path");
const crypto = require("crypto");

const uuid = () => crypto.randomUUID();

const LCD_W = 480;
const LCD_H = 640;

const C = {
    bg: "#0d1117",
    panel: "#161d27",
    panel2: "#1e2733",
    accent: "#4db8ff",
    accentDim: "#1f6fa8",
    ok: "#1f7a4c",
    busy: "#8a2f2f",
    text: "#e8eef5",
    muted: "#8899aa",
    line: "#2b3644",
};

/**
 * Font built-in, PHAI khop CONFIG_LV_FONT_MONTSERRAT_* trong sdkconfig.
 * sdkconfig hien chi bat 14 / 16 / 20 (va 14 CO trong sdkconfig.defaults).
 * Dung font khac -> link error "undefined reference to lv_font_montserrat_NN".
 */
const F = {
    xs: "MONTSERRAT_14",
    sm: "MONTSERRAT_14",
    md: "MONTSERRAT_16",
    lg: "MONTSERRAT_20",
    xl: "MONTSERRAT_20",
};

const FLAGS_BOX =
    "CLICK_FOCUSABLE|GESTURE_BUBBLE|PRESS_LOCK|SCROLLABLE|SCROLL_CHAIN_HOR|" +
    "SCROLL_CHAIN_VER|SCROLL_ELASTIC|SCROLL_MOMENTUM|SCROLL_WITH_ARROW|SNAPPABLE";

const FLAGS_BTN =
    "PRESS_LOCK|CLICK_FOCUSABLE|GESTURE_BUBBLE|SNAPPABLE|SCROLL_ELASTIC|" +
    "SCROLL_ON_FOCUS|SCROLL_MOMENTUM|SCROLL_CHAIN|CHECKABLE|SCROLL_WITH_ARROW";

/* ----------------------------------------------------------- style helpers */

function sd(parts) {
    const definition = {};
    for (const p of Object.keys(parts)) {
        definition[p] = {};
        for (const s of Object.keys(parts[p])) definition[p][s] = parts[p][s];
    }
    return { objID: uuid(), definition };
}

function box(bg, radius, border) {
    return sd({
        MAIN: {
            DEFAULT: {
                bg_color: bg,
                bg_opa: 255,
                radius: radius || 0,
                border_width: border ? 1 : 0,
                border_color: border || C.line,
                pad_top: 0,
                pad_bottom: 0,
                pad_left: 0,
                pad_right: 0,
            },
        },
    });
}

function txt(color, font, align) {
    const l = {};
    l.MAIN = { DEFAULT: {} };
    l.MAIN.DEFAULT.text_color = color;
    l.MAIN.DEFAULT.text_font = font;
    if (align) l.MAIN.DEFAULT.text_align = align;
    return sd(l);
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
        widgetFlags: o.flags || FLAGS_BOX,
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
    o.flags = o.flags || FLAGS_BOX;
    const w = base("LVGLContainerWidget", o);
    w.groupIndex = 0;
    return w;
}

function lab(text, o) {
    o = o || {};
    o.flags = FLAGS_BOX;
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
    o.clickable = false;
    const w = base("LVGLButtonWidget", o);
    w.groupIndex = 0;
    if (o.checked !== undefined) {
        w.checkedState = o.checked;
        w.checkedStateType = "literal";
    }
    if (text !== null) {
        w.children = [
            lab(text, {
                left: 0,
                top: 0,
                width: (o.width || 100) - 12,
                height: (o.height || 44) - 8,
                localStyles: txt(o.textColor || C.text, o.font || F.md, "CENTER"),
            }),
        ];
    }
    return w;
}

function bar(o) {
    o = o || {};
    o.flags = FLAGS_BOX;
    const w = base("LVGLBarWidget", o);
    w.groupIndex = 0;
    w.rangeMin = o.rangeMin || 0;
    w.rangeMinType = "literal";
    w.rangeMax = o.rangeMax || 100;
    w.rangeMaxType = "literal";
    w.value = String(o.value || 0);
    w.valueType = "literal";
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

/** Action component: chuyen man. */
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
                speed: 200,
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
        flags: FLAGS_BOX,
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

/** Thanh tieu de dung chung: tieu de + phu de + nut phai. */
function header(pfx, title, subtitle, btnLabel, btnId) {
    return cont({
        left: 0,
        top: 0,
        width: LCD_W,
        height: 64,
        localStyles: box(C.panel, 0),
        children: [
            id(lab(title, { left: 16, top: 8, width: 240, height: 26, localStyles: txt(C.text, F.lg) }), pfx + "_title"),
            id(lab(subtitle, { left: 16, top: 36, width: 260, height: 20, localStyles: txt(C.muted, F.xs) }), pfx + "_sub"),
            id(
                btn(btnLabel, {
                    left: LCD_W - 128,
                    top: 16,
                    width: 112,
                    height: 32,
                    font: F.xs,
                    textColor: C.accent,
                    localStyles: sd({
                        MAIN: {
                            DEFAULT: {
                                bg_color: C.panel2,
                                bg_opa: 255,
                                radius: 8,
                                border_width: 1,
                                border_color: C.accentDim,
                                shadow_opa: 0,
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
    const TOP = 72;
    const INPUT_H = 84;
    const LIST_H = LCD_H - INPUT_H - TOP - 8;

    const demo = [
        ["Chao ban. Ban gui xe o cong nao?", false, 0],
        ["Toi vua gui xe o cong A", true, 64],
        ["Da ghi nhan. Con 7 cho trong.", false, 128],
    ].map(function (it) {
        const mine = it[1];
        const bw = 300;
        const bh = 56;
        return id(
            cont({
                left: mine ? LCD_W - 16 - bw : 16,
                top: it[2],
                width: bw,
                height: bh,
                flags: FLAGS_BOX,
                localStyles: sd({
                    MAIN: {
                        DEFAULT: {
                            bg_color: mine ? C.accentDim : C.panel2,
                            bg_opa: 255,
                            radius: 12,
                            border_width: 0,
                            pad_top: 8,
                            pad_bottom: 8,
                            pad_left: 12,
                            pad_right: 12,
                        },
                    },
                }),
                children: [lab(it[0], { left: 0, top: 0, width: bw - 24, height: bh - 16, localStyles: txt(C.text, F.sm) })],
            }),
            "bubble_" + it[2]
        );
    });

    return page(
        "chat",
        [
            header("chat", "Tro ly do xe", "UART: --", "Bai do", "nav_slots"),
            id(
                cont({
                    left: 8,
                    top: TOP,
                    width: LCD_W - 16,
                    height: LIST_H,
                    flags: FLAGS_BOX,
                    localStyles: box(C.bg, 14),
                    children: demo,
                }),
                "chat_list"
            ),
            cont({
                left: 0,
                top: LCD_H - INPUT_H,
                width: LCD_W,
                height: INPUT_H,
                flags: FLAGS_BOX,
                localStyles: sd({
                    MAIN: {
                        DEFAULT: {
                            bg_color: C.panel,
                            bg_opa: 255,
                            radius: 0,
                            border_width: 0,
                            pad_top: 10,
                            pad_bottom: 10,
                            pad_left: 12,
                            pad_right: 12,
                        },
                    },
                }),
                children: [
                    id(
                        area({
                            left: 0,
                            top: 0,
                            width: LCD_W - 24 - 88,
                            height: INPUT_H - 20,
                            placeholder: "Hoi tro ly...",
                            maxLength: 60,
                            localStyles: sd({
                                MAIN: {
                                    DEFAULT: {
                                        bg_color: C.panel2,
                                        bg_opa: 255,
                                        radius: 10,
                                        border_width: 1,
                                        border_color: C.line,
                                        text_color: C.text,
                                        text_font: F.md,
                                        pad_top: 8,
                                        pad_bottom: 8,
                                        pad_left: 12,
                                        pad_right: 12,
                                    },
                                },
                            }),
                        }),
                        "chat_input"
                    ),
                    id(
                        btn("Gui", {
                            left: LCD_W - 24 - 80,
                            top: 0,
                            width: 80,
                            height: INPUT_H - 20,
                            font: F.md,
                            localStyles: sd({
                                MAIN: {
                                    DEFAULT: {
                                        bg_color: C.accentDim,
                                        bg_opa: 255,
                                        radius: 10,
                                        border_width: 0,
                                        shadow_opa: 0,
                                    },
                                    PRESSED: { bg_color: C.accent, bg_opa: 255 },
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
    const GRID_TOP = 92;
    const CW = 84;
    const CH = 84;
    const GAP = 8;
    const LEFT = 16;

    const cells = [];
    for (let i = 0; i < 10; i++) {
        const col = i % 5;
        const row = Math.floor(i / 5);
        cells.push(
            id(
                cont({
                    left: LEFT + col * (CW + GAP),
                    top: GRID_TOP + row * (CH + GAP),
                    width: CW,
                    height: CH,
                    flags: FLAGS_BOX,
                    localStyles: sd({
                        MAIN: {
                            DEFAULT: {
                                bg_color: C.ok,
                                bg_opa: 255,
                                radius: 10,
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
                        lab(String(i + 1), { left: 0, top: 14, width: CW, height: 28, localStyles: txt(C.text, F.lg, "CENTER") }),
                        lab("trong", { left: 0, top: 46, width: CW, height: 20, localStyles: txt(C.text, F.xs, "CENTER") }),
                    ],
                }),
                "slot_" + (i + 1)
            )
        );
    }

    const recentTop = GRID_TOP + 2 * (CH + GAP) + 20;

    return page(
        "slots",
        [
            header("slots", "Bai do xe", "Cho trong: --", "Chat", "nav_chat"),
            cont({
                left: 0,
                top: 0,
                width: LCD_W,
                height: LCD_H,
                flags: FLAGS_BOX,
                localStyles: box(C.bg, 0),
                children: cells,
            }),
            cont({
                left: 16,
                top: recentTop,
                width: LCD_W - 32,
                height: 150,
                flags: FLAGS_BOX,
                localStyles: box(C.panel, 12),
                children: [
                    id(lab("Vao gan nhat", { left: 12, top: 10, width: 200, height: 20, localStyles: txt(C.muted, F.xs) }), "recent_title"),
                    id(lab("--", { left: 12, top: 40, width: LCD_W - 56, height: 24, localStyles: txt(C.text, F.sm) }), "recent_1"),
                    id(lab("--", { left: 12, top: 70, width: LCD_W - 56, height: 24, localStyles: txt(C.text, F.sm) }), "recent_2"),
                    id(lab("--", { left: 12, top: 100, width: LCD_W - 56, height: 24, localStyles: txt(C.text, F.sm) }), "recent_3"),
                ],
            }),
        ],
        [navAction("chat")]
    );
}

/* --------------------------------------------------------- man cai dat */

function settingsRow(top, name, value, rid) {
    return cont({
        left: 16,
        top: top,
        width: LCD_W - 32,
        height: 52,
        flags: FLAGS_BOX,
        localStyles: box(C.panel, 10),
        children: [
            lab(name, { left: 12, top: 15, width: 220, height: 22, localStyles: txt(C.text, F.sm) }),
            id(
                lab(value, {
                    left: 240,
                    top: 15,
                    width: LCD_W - 32 - 240 - 12,
                    height: 22,
                    localStyles: txt(C.muted, F.sm, "RIGHT"),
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
            header("set", "Cai dat", "ESP32-P4", "Chat", "nav_chat_settings"),
            cont({
                left: 0,
                top: 0,
                width: LCD_W,
                height: LCD_H,
                flags: FLAGS_BOX,
                localStyles: box(C.bg, 0),
                children: [
                    settingsRow(80, "UART S3", "115200 8N1", "set_uart"),
                    settingsRow(140, "Slot tong", "10", "set_slots"),
                    settingsRow(200, "The SD", "--", "set_sd"),
                    settingsRow(260, "Model LLM", "chua nap", "set_model"),
                    settingsRow(320, "Phien ban", "0.1.0", "set_version"),
                ],
            }),
        ],
        []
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
                darkTheme: true,
                description: "UI chatbot do xe cho ESP32-P4, panel 480x640 doc",
                image: "",
                keywords: "esp32-p4 chatbot lvgl",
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
        themes: [{ objID: uuid(), name: "default", colors: [C.text, C.bg] }],
    };
}

/* --------------------------------------------------------------- font */

/**
 * Font rong: chi khai bao de docs.eez/fonts.ep giu duong dan.
 *
 * KHONG co embeddedFontFile / lvglBinFile -> EEZ Studio chi sinh dong
 * `extern const lv_font_t ui_font_<name>;` trong fonts.h. Bien dich firmware
 * se that bai tru khi ta cung cap dinh nghia, nen ta KHONG khai bao font o
 * day; UI dung MONTSERRAT_* built-in qua text_font cua style.
 */
function demoFont() {
    return null;
}

/* ------------------------------------------------------------------ main */

const templates = JSON.parse(fs.readFileSync(path.join(__dirname, "build-templates.json"), "utf8"));

const outDir = path.resolve(__dirname, "..", "..", "firmware", "esp32-p4-chatbot", "ui");
const outFile = path.join(outDir, "design.eez-project");

const project = buildProject();
project.themesVersion = 1;

fs.mkdirSync(outDir, { recursive: true });
fs.writeFileSync(outFile, JSON.stringify(project, null, 2) + "\n", "utf8");

fs.mkdirSync(outDir, { recursive: true });
fs.writeFileSync(outFile, JSON.stringify(project, null, 2) + "\n", "utf8");

const kb = (fs.statSync(outFile).size / 1024).toFixed(1);
console.log("wrote " + outFile + " (" + kb + " KB)");
console.log("pages: " + project.userPages.map(function (p) { return p.name; }).join(", "));

