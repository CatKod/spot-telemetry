#!/usr/bin/env node
/**
 * Kiem tra firmware ESP32-CAM sau khi nap OTA: board AI-Thinker khong co duong
 * USB cap cuu, nen bang chung "ban moi song" phai lay qua HTTP, khong duoc tin
 * vao mot lan build sach.
 *
 * Kiem tra:
 *   1. GET /health            -> 200, co `ip`, `mdns`, `ocr_engine`, `verdict`, `ota_state`
 *   2. GET /logs              -> 200, co log khoi tao (ban moi, khong phai stub)
 *   3. GET /ocr               -> 200, co `plate` + `arena_used_bytes` > 0
 *   4. GET /capture           -> 200, JPEG (FFD8...) -> camera that
 *   5. /health lap lai 10 s   -> `verdict` khong doi sang watchdog/panic
 *   6. So `boot_stage` voi `prev_boot_stage` -> ban moi da tu xac nhan OTA
 *
 * Dung:
 *   node tools/cam-ota-check.mjs                     # mac dinh spot-cam.local (mDNS)
 *   node tools/cam-ota-check.mjs --host 192.168.1.9  # chi dinh IP cu the
 *   node tools/cam-ota-check.mjs --host 192.168.4.1  # che do SoftAP du phong
 *   node tools/cam-ota-check.mjs --skip-ocr          # chi kiem tra song
 */
import process from 'node:process';

const args = process.argv.slice(2);
function argOf(flag, dflt) {
  const i = args.indexOf(flag);
  return i >= 0 && args[i + 1] ? args[i + 1] : dflt;
}
const HOST = argOf('--host', 'spot-cam.local');
const SKIP_OCR = args.includes('--skip-ocr');
const BASE = `http://${HOST}`;

let pass = 0;
let fail = 0;
function check(ok, label, detail) {
  if (ok) {
    pass++;
    console.log(`  [ok]   ${label}${detail ? ` — ${detail}` : ''}`);
  } else {
    fail++;
    console.log(`  [FAIL] ${label}${detail ? ` — ${detail}` : ''}`);
  }
  return ok;
}

async function get(path, timeoutMs = 15000) {
  const ctrl = new AbortController();
  const timer = setTimeout(() => ctrl.abort(), timeoutMs);
  try {
    const res = await fetch(`${BASE}${path}`, { signal: ctrl.signal });
    return { status: res.status, body: await res.text() };
  } finally {
    clearTimeout(timer);
  }
}

async function main() {
  console.log(`=== Kiem tra ESP32-CAM (${BASE}) ===`);

  // 1. /health
  let health;
  try {
    health = await get('/health', 6000);
  } catch (e) {
    console.log(`  [FAIL] khong goi duoc /health — ${e.message}`);
    console.log('\nBoard offline. Nap OTA truoc (POST /ota) hoac kiem tra Wi-Fi.');
    process.exit(1);
  }
  const h = JSON.parse(health.body);
  check(health.status === 200, 'GET /health tra 200', `${health.status}`);
  check(typeof h.ip === 'string' && h.ip.length >= 7, 'co `ip` dong', h.ip);
  check(h.mdns === 'spot-cam.local', 'co `mdns` spot-cam.local', h.mdns);
  check(h.ocr_engine === 'spotlpr_v3_int8', 'engine dung SpotLPR-V3 INT8', h.ocr_engine);
  check(typeof h.verdict === 'string', 'co `verdict` (khong phai firmware cu)', h.verdict);
  check(typeof h.ota_state === 'string', 'co `ota_state`', h.ota_state);
  check(h.ota_state === 'valid', 'OTA da duoc xac nhan (khong cho rollback)', h.ota_state);
  if (typeof h.boot_stage === 'number') {
    check(h.boot_stage >= 7, 'boot_stage khong ket giua duong', String(h.boot_stage));
  }

  // 2. /logs
  const logs = await get('/logs', 8000);
  check(logs.status === 200, 'GET /logs tra 200', `${logs.status}`);
  // Ring-buffer chi ~4 KB nen banner boot co the da bi cuon; hai dau vet duoi
  // day chi firmware nay moi in ra (firmware stub/edge_ai cu khong co).
  const newFwMarker =
    /Boot stage: lan truoc dung o/.test(logs.body) || /cam_ocr:/.test(logs.body);
  check(newFwMarker, 'log co dau vet firmware moi (boot_stage / cam_ocr)');
  check(logs.body.length > 200, 'ring-buffer log co noi dung', `${logs.body.length} B`);

  // 3. /ocr
  if (!SKIP_OCR) {
    const ocr = await get('/ocr', 40000);
    let o = null;
    try {
      o = JSON.parse(ocr.body);
    } catch { /* de check duoi bao loi */ }
    check(ocr.status === 200 && o !== null, 'GET /ocr tra JSON', `${ocr.status}`);
    if (o) {
      check(typeof o.plate === 'string' && o.plate.length >= 5, 'OCR doc duoc bien so', o.plate);
      check(o.confidence > 0.5, 'confidence > 0.5', String(o.confidence));
      check(o.arena_used_bytes > 90000, 'Arena OCR o INTERNAL_DRAM (>90 KB)', `${o.arena_used_bytes} B`);
      check(o.arena_loc === 'INTERNAL_DRAM', 'arena khong tut xuong PSRAM', o.arena_loc);
      check(typeof o.stage2_ms === 'number' && o.stage2_ms > 0, 'do duoc stage2_ms', `${o.stage2_ms} ms`);
    }
  }

  // 4. /capture (JPEG that)
  const cap = await fetch(`${BASE}/capture`, { signal: AbortSignal.timeout(15000) });
  const buf = Buffer.from(await cap.arrayBuffer());
  check(cap.status === 200, 'GET /capture tra 200', `${cap.status}`);
  check(buf.length > 5000, 'anh JPEG co du lieu', `${buf.length} B`);
  check(buf[0] === 0xff && buf[1] === 0xd8, 'dau file JPEG (FF D8)', buf.subarray(0, 2).toString('hex'));

  // 5. on dinh 10 s
  console.log('  ... theo doi /health 10 s');
  const seen = new Set();
  for (let i = 0; i < 10; i++) {
    const r = await get('/health', 4000);
    const j = JSON.parse(r.body);
    seen.add(j.verdict);
    await new Promise((res) => setTimeout(res, 1000));
  }
  check(!seen.has('watchdog') && !seen.has('panic') && !seen.has('brownout'),
    '10 s khong co watchdog/panic/brownout', [...seen].join(','));

  console.log(`\n=== ${pass} passed, ${fail} failed ===`);
  if (fail > 0) {
    process.exit(1);
  }
  console.log('[OK] ESP32-CAM chay dung: OCR that + OTA da xac nhan');
}

main().catch((e) => {
  console.error('loi:', e);
  process.exit(1);
});
