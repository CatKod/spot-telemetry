#!/usr/bin/env node
/**
 * Chan secret lot vao file DUOC TRACK boi git.
 *
 * VI SAO CO FILE NAY:
 *   Mot API key da tung bi dan thang vao `firmware/esp32-s3-gateway/main/port_cloud.c`
 *   va `supabase/functions/ingest-telemetry/index.ts` — ca hai deu la file tracked,
 *   nen key len GitHub ngay khi commit. Repo nay la PUBLIC.
 *
 *   `.gitignore` chi bao ve file CO TEN da biet (`*.local.h`, `.env`). No khong
 *   ngan duoc ai do dan key vao mot file `.c` binh thuong. Script nay lam viec do.
 *
 * KHONG BAO GIO in gia tri secret ra stdout — chi in duong dan va so dong. Log CI
 * tren repo public cung la noi khong duoc ro ri.
 *
 * Dung:
 *   node tools/check-no-secrets.mjs
 *   node tools/check-no-secrets.mjs --staged   # chi xet file trong index (pre-commit)
 *
 * Bo qua mot dong khi that su khong phai secret (vi du chuoi mau trong docs):
 *   them comment `allow-secret` tren cung dong do.
 */

import { execFileSync } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const STAGED_ONLY = process.argv.includes('--staged');

/**
 * Mau nhan dang secret. Moi mau phai du dac hieu de khong bao sai (false
 * positive) tren ma nguon binh thuong — mot guard keu oan se bi tat, va khi bi
 * tat thi no khong con bao ve gi.
 */
const PATTERNS = [
  // Supabase: publishable/secret key co tien to ro rang.
  { name: 'Supabase key', re: /\bsb_(?:publishable|secret)_[A-Za-z0-9_-]{20,}/ },
  // Supabase legacy: JWT mang claim "role":"anon" hoac "service_role".
  { name: 'Supabase JWT', re: /\beyJ[A-Za-z0-9_-]{10,}\.eyJ[A-Za-z0-9_-]{10,}\.[A-Za-z0-9_-]{10,}/ },
  // OpenAI / Anthropic / Google / GitHub / Groq / Stripe.
  { name: 'OpenAI/Anthropic key', re: /\bsk-(?:ant-|proj-)?[A-Za-z0-9_-]{32,}/ },
  { name: 'Groq key', re: /\bgsk_[A-Za-z0-9]{32,}/ },
  { name: 'Google API key', re: /\bAIza[0-9A-Za-z_-]{30,}/ },
  { name: 'GitHub token', re: /\bgh[pousr]_[A-Za-z0-9]{30,}/ },
  { name: 'Stripe key', re: /\b(?:sk|rk)_(?:live|test)_[A-Za-z0-9]{20,}/ },
  // PEM private key.
  { name: 'Private key block', re: /-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----/ },
  // Gan truc tiep: apikey = "..." / password: "..." voi chuoi du dai.
  {
    name: 'Gan key/pass truc tiep',
    re: /(?:\bapi[_-]?key|\bsecret[_-]?key|\bpassword|\bpasswd|\btoken)\s*[:=]\s*["'][^"'\s]{12,}["']/i,
  },
];

/**
 * File duoc mien truy: tai lieu huong dan va file mau PHAI nhac den ten bien,
 * va doi khi can vi du dinh dang. Chung khong chua gia tri that.
 */
const ALLOWED_FILES = [
  /^docs\//,
  /\.example\.h$/,
  /^\.env\.example$/,
  /^tools\/check-no-secrets\.mjs$/, // chinh file nay chua cac mau regex
  /^tools\/gen-firmware-secrets\.mjs$/,
  /^README\.md$/,
  /\.md$/,
];

const ALLOW_MARKER = 'allow-secret';

function git(args) {
  return execFileSync('git', args, { cwd: ROOT, encoding: 'utf8', maxBuffer: 64 * 1024 * 1024 });
}

/**
 * Danh sach file can quet.
 *
 * `--diff-filter=d` loai file da xoa (khong con noi dung de quet); `-z` giu
 * nguyen ten file co dau cach.
 */
function listFiles() {
  const args = STAGED_ONLY
    ? ['diff', '--cached', '--name-only', '-z', '--diff-filter=d']
    : ['ls-files', '-z'];
  return git(args).split('\0').filter(Boolean);
}

/** Noi dung tung file, doc thang tu dia (tracked = co trong working tree). */
function fileContent(path) {
  try {
    return readFileSync(join(ROOT, path), 'utf8');
  } catch {
    return null; // File da xoa tren dia hoac khong doc duoc — bo qua.
  }
}

const hits = [];
let scanned = 0;

for (const path of listFiles()) {
  if (ALLOWED_FILES.some((re) => re.test(path))) continue;

  const content = fileContent(path);
  if (content === null) continue;
  scanned += 1;

  const lines = content.split(/\r?\n/);
  for (let i = 0; i < lines.length; i += 1) {
    const line = lines[i];
    if (line.includes(ALLOW_MARKER)) continue;
    for (const { name, re } of PATTERNS) {
      if (re.test(line)) {
        hits.push({ path, line: i + 1, name });
        break;
      }
    }
  }
}

console.log(`[secrets] da quet ${scanned} file${STAGED_ONLY ? ' trong index' : ' tracked'}`);

if (hits.length === 0) {
  console.log('[OK] khong phat hien secret trong file duoc track');
  process.exit(0);
}

console.error(`\n[FAIL] phat hien ${hits.length} cho nghi la secret trong file duoc track:\n`);
for (const h of hits) {
  // Chi in duong dan, so dong va LOAI secret. Gia tri khong bao gio duoc in:
  // log cua CI tren repo public la mot kenh ro ri.
  console.error(`  ${h.path}:${h.line}  (${h.name})`);
}
console.error(`
Cach sua:
  1. Chuyen gia tri that sang \`.env\` o goc repo (da bi .gitignore loai).
     Voi firmware: \`node tools/gen-firmware-secrets.mjs\` sinh header tu do.
  2. Trong code chi doc qua bien/header sinh ra, khong viet gia tri.
  3. Neu chuoi do that su khong phai secret, them comment \`allow-secret\`
     tren cung dong de mien tru.
  4. Da lo commit thi phai ROTATE key — xoa khoi commit moi khong lay lai duoc
     ban da bi clone/fork. Xem docs/secrets-hygiene.md.
`);
process.exit(1);
