#!/usr/bin/env node
/**
 * Sinh `firmware/shared/*.local.h` TU BIEN MOI TRUONG (`.env` o goc repo + env
 * cua shell), thay vi bat nguoi dung dien tay hai file header.
 *
 * VI SAO CAN BUOC TRUNG GIAN NAY:
 *   - Truoc day muon doi Wi-Fi hay API key phai mo `wifi_secrets.local.h` /
 *     `spot_secrets.local.h` sua tay. Hai file do da bi `.gitignore` loai nen
 *     khong ai thay chung trong `git status`, va mot lan sua tay sai (hoac mot
 *     lan "tien tay" dan key vao file NGUON dang duoc track) la ro ri thang len
 *     GitHub. Loi nay da xay ra that: mot API key bi dan thang vao
 *     `port_cloud.c` va `index.ts` cua Edge Function.
 *   - Gio chi co MOT nguon su that la `.env` (cung file ma backend dung). Header
 *     duoc sinh ra tu do, va deu nam trong `.gitignore`.
 *
 * KHONG IN GIA TRI BI MAT ra stdout — chi in TEN bien va do dai. Log cua build
 * khong duoc chua mat khau.
 *
 * Dung:
 *   node tools/gen-firmware-secrets.mjs            # sinh file (bo qua neu khong doi)
 *   node tools/gen-firmware-secrets.mjs --check     # chi kiem tra, exit 1 neu thieu
 *   node tools/gen-firmware-secrets.mjs --quiet     # cho hook CMake
 */

import { existsSync, readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const SHARED = join(ROOT, 'firmware', 'shared');

const argv = new Set(process.argv.slice(2));
const CHECK_ONLY = argv.has('--check');
const QUIET = argv.has('--quiet');

/**
 * Doc `.env` kieu KEY=VALUE, bo qua comment va dong trong.
 *
 * Khong dung thu vien ngoai: script nay phai chay duoc ngay sau `git clone` ma
 * chua `pnpm install`, vi no nam tren duong build firmware.
 *
 * Gia tri duoc giu NGUYEN VAN (khong trim dau nhay trong): mat khau Wi-Fi co the
 * chua dau cach hoac dau `#`, va cat nham se lam sai mat khau ma khong co loi nao
 * bao — chi thay board khong vao duoc mang.
 */
function parseDotEnv(path) {
  const out = {};
  if (!existsSync(path)) return out;
  for (const rawLine of readFileSync(path, 'utf8').split(/\r?\n/)) {
    const line = rawLine.trim();
    if (!line || line.startsWith('#')) continue;
    const eq = line.indexOf('=');
    if (eq <= 0) continue;
    const key = line.slice(0, eq).trim();
    let value = line.slice(eq + 1);
    // Chi bo nhay bao quanh khi CA HAI dau deu la cung mot loai nhay.
    if (value.length >= 2) {
      const first = value[0];
      const last = value[value.length - 1];
      if ((first === '"' || first === "'") && first === last) {
        value = value.slice(1, -1);
      }
    }
    out[key] = value;
  }
  return out;
}

const dotenv = parseDotEnv(join(ROOT, '.env'));

/** Uu tien env cua shell, roi den `.env`. Rong = coi nhu khong co. */
function pick(...names) {
  for (const name of names) {
    const fromShell = process.env[name];
    if (fromShell !== undefined && fromShell !== '') return fromShell;
    const fromFile = dotenv[name];
    if (fromFile !== undefined && fromFile !== '') return fromFile;
  }
  return '';
}

/**
 * Escape mot chuoi C de nhung vao `"..."`.
 *
 * Bat buoc phai lam: mat khau Wi-Fi that cua phong demo co the chua `\` hoac
 * `"`. Nhung thang vao header se lam vo cu phap C, hoac te hon la lam chuoi bi
 * cat ngan ma trinh bien dich van im lang — sai mat khau, khong co canh bao.
 */
function cString(value) {
  let out = '';
  for (const ch of value) {
    switch (ch) {
      case '\\': out += '\\\\'; break;
      case '"':  out += '\\"';  break;
      case '\n': out += '\\n';  break;
      case '\r': out += '\\r';  break;
      case '\t': out += '\\t';  break;
      default:
        // Ky tu dieu khien khac: chuyen sang escape octal de khong lot byte la.
        if (ch < ' ' || ch === '\x7f') {
          out += '\\' + ch.charCodeAt(0).toString(8).padStart(3, '0');
        } else {
          out += ch;
        }
    }
  }
  return out;
}

/* ---------------------------------------------------------------------------
 * Gia tri dau vao
 * ------------------------------------------------------------------------- */

// MQTT: `MQTT_URL` cua backend dung dang `mqtt://host:port`. Header can ca URL.
const mqttUri = pick('SPOT_MQTT_URI', 'MQTT_URL');
const mqttUser = pick('SPOT_MQTT_USER', 'MQTT_USER');
const mqttPass = pick('SPOT_MQTT_PASS', 'MQTT_PASS');
const mqttPrefix = pick('SPOT_MQTT_TOPIC_PREFIX', 'MQTT_TOPIC_PREFIX') || 'spot-telemetry';

// Cloud ingest: URL Edge Function suy ra tu SUPABASE_URL neu khong khai rieng.
const supabaseUrl = pick('SUPABASE_URL');
const cloudUrl =
  pick('SPOT_CLOUD_INGEST_URL') ||
  (supabaseUrl ? `${supabaseUrl.replace(/\/+$/, '')}/functions/v1/ingest-telemetry` : '');
// Key gui kem header `apikey`. Publishable key la dung loai cho thiet bi:
// service_role key KHONG bao gio duoc nap vao firmware.
const cloudKey = pick('INGEST_API_KEY', 'SPOT_CLOUD_API_KEY', 'SUPABASE_ANON_KEY');

const wifi = [
  { idx: 0, ssid: pick('SPOT_WIFI_0_SSID', 'WIFI_0_SSID'), pass: pick('SPOT_WIFI_0_PASS', 'WIFI_0_PASS') },
  { idx: 1, ssid: pick('SPOT_WIFI_1_SSID', 'WIFI_1_SSID'), pass: pick('SPOT_WIFI_1_PASS', 'WIFI_1_PASS') },
];
const wifiApPass = pick('SPOT_WIFI_AP_PASS') || 'spot12345';

/* ---------------------------------------------------------------------------
 * Kiem tra truoc khi ghi
 * ------------------------------------------------------------------------- */

const problems = [];
if (mqttUri && (!mqttUser || !mqttPass)) {
  problems.push('MQTT_URL co nhung thieu MQTT_USER / MQTT_PASS');
}
if (!mqttUri) {
  problems.push('thieu MQTT_URL -> gateway se chay offline (SPOT_MQTT_ENABLED=0)');
}
const hasAnyWifi = wifi.some((w) => w.ssid);
if (!hasAnyWifi) {
  problems.push('thieu SPOT_WIFI_0_SSID -> ca hai board se di thang vao SoftAP');
}
if (cloudUrl && !cloudKey) {
  problems.push('co URL ingest nhung thieu INGEST_API_KEY / SUPABASE_ANON_KEY -> ingest se tat');
}

/* ---------------------------------------------------------------------------
 * Noi dung header
 * ------------------------------------------------------------------------- */

const GENERATED_BANNER = `/*
 * FILE NAY DUOC SINH TU DONG — DUNG SUA TAY.
 *
 * Nguon: .env o goc repo (hoac bien moi truong cua shell), qua
 * \`node tools/gen-firmware-secrets.mjs\`. Sua .env roi build lai; sua truc tiep
 * file nay se bi ghi de o lan build sau.
 *
 * File nam trong .gitignore (mau \`*.local.h\` duoi \`firmware/\`) nen khong bao
 * gio duoc commit. Neu ban dang doc no tren GitHub thi da co su co ro ri.
 *
 * (Khong viet nguyen mau glob "sao sao gach cheo sao dot local.h" trong comment
 *  nay: cap "sao gach cheo" trong do se DONG comment ngay tai dong do.)
 */
`;

const wifiHeader = `${GENERATED_BANNER}#ifndef WIFI_SECRETS_LOCAL_H
#define WIFI_SECRETS_LOCAL_H

/* ---- Slot 0: mang chinh ------------------------------------------------ */
#define SPOT_WIFI_0_SSID "${cString(wifi[0].ssid)}"
#define SPOT_WIFI_0_PASS "${cString(wifi[0].pass)}"

/* ---- Slot 1: mang du phong (SSID 1 ky tu van hop le) ------------------- */
#define SPOT_WIFI_1_SSID "${cString(wifi[1].ssid)}"
#define SPOT_WIFI_1_PASS "${cString(wifi[1].pass)}"

/* ---- SoftAP du phong khi ca hai mang STA that bai ---------------------- */
#define SPOT_WIFI_AP_PASS "${cString(wifiApPass)}"

#endif /* WIFI_SECRETS_LOCAL_H */
`;

const spotHeader = `${GENERATED_BANNER}#ifndef SPOT_SECRETS_LOCAL_H
#define SPOT_SECRETS_LOCAL_H

/* 1 = dung MQTT, 0 = chay offline (van dieu khien cong + hien thi man hinh). */
#define SPOT_MQTT_ENABLED ${mqttUri ? 1 : 0}

#define SPOT_MQTT_URI "${cString(mqttUri)}"
#define SPOT_MQTT_USER "${cString(mqttUser)}"
#define SPOT_MQTT_PASS "${cString(mqttPass)}"
#define SPOT_MQTT_TOPIC_PREFIX "${cString(mqttPrefix)}"

/* Day HTTPS truc tiep len Supabase Edge Function (khong can mqtt-bridge).
 * Dung publishable/anon key — KHONG BAO GIO dung service_role key o day. */
#define SPOT_CLOUD_ENABLED ${cloudUrl && cloudKey ? 1 : 0}
#define SPOT_CLOUD_INGEST_URL "${cString(cloudUrl)}"
#define SPOT_CLOUD_API_KEY "${cString(cloudKey)}"

#endif /* SPOT_SECRETS_LOCAL_H */
`;

/** Ghi chi khi noi dung doi. Tra ve true neu da ghi. */
function writeIfChanged(path, content) {
  if (existsSync(path) && readFileSync(path, 'utf8') === content) return false;
  if (CHECK_ONLY) return false;
  mkdirSync(dirname(path), { recursive: true });
  writeFileSync(path, content, 'utf8');
  return true;
}

if (!QUIET) {
  for (const p of problems) console.warn(`[canh bao] ${p}`);
}

if (CHECK_ONLY) {
  // Che do CI: khong sinh file, chi bao loi cau hinh. Khong bao gio in gia tri.
  const missing = problems.filter((p) => !p.includes('offline'));
  if (missing.length > 0) {
    console.error(`[FAIL] ${missing.length} van de cau hinh firmware secret:`);
    for (const p of missing) console.error(`  - ${p}`);
    process.exit(1);
  }
  if (!QUIET) console.log('[OK] cau hinh firmware secret day du');
  process.exit(0);
}

const wroteWifi = writeIfChanged(join(SHARED, 'wifi_secrets.local.h'), wifiHeader);
const wroteSpot = writeIfChanged(join(SHARED, 'spot_secrets.local.h'), spotHeader);

if (!QUIET) {
  const describe = (name, written, path) =>
    `  ${written ? 'ghi moi' : 'khong doi'}  ${name}`;
  console.log('[secrets] sinh header tu .env:');
  console.log(describe('wifi_secrets.local.h', wroteWifi, ''));
  console.log(describe('spot_secrets.local.h', wroteSpot, ''));
  // Chi in TEN va DO DAI — khong bao gio in gia tri.
  const mask = (label, value) =>
    console.log(`  ${label.padEnd(22)} ${value ? `${value.length} ky tu` : 'TRONG'}`);
  mask('MQTT_URI', mqttUri);
  mask('MQTT_USER', mqttUser);
  mask('MQTT_PASS', mqttPass);
  mask('WIFI_0_SSID', wifi[0].ssid);
  mask('WIFI_0_PASS', wifi[0].pass);
  mask('WIFI_1_SSID', wifi[1].ssid);
  mask('CLOUD_INGEST_URL', cloudUrl);
  mask('CLOUD_API_KEY', cloudKey);
}
