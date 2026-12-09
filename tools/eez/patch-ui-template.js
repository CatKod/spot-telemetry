/* Vá template ui.c: include <string.h>, va load man chat. Chay 1 lan. */
"use strict";
const fs = require("fs");
const path = require("path");

const p = path.join(__dirname, "build-templates.json");
const t = JSON.parse(fs.readFileSync(p, "utf8"));
const ui = t.files.find((f) => f.fileName === "ui.c");

ui.template = ui.template.replace(
    "#include \"ui.h\"",
    "#include <string.h>\n\n#include \"ui.h\""
);
ui.template = ui.template.replace("loadScreen(SCREEN_ID_MAIN);", "loadScreen(SCREEN_ID_CHAT);");

fs.writeFileSync(p, JSON.stringify(t, null, 2) + "\n", "utf8");
console.log("patched ui.c template");
