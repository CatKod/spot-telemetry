#!/usr/bin/env node
/**
 * Build + chay unit test cho logic portable cua firmware (khong can board).
 *
 *   node tools/test-firmware.mjs
 *
 * Yeu cau: gcc (hoac clang) co san. KHONG can ARM toolchain — cross-compile that
 * cho STM32H7 se chay tren may khi co board (xem docs/hardware-bringup-checklist.md).
 */

import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { delimiter, dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const OUT_DIR = join(tmpdir(), 'spot-firmware-test');
mkdirSync(OUT_DIR, { recursive: true });

const CC = process.env.CC ?? 'gcc';
const CFLAGS = ['-std=c11', '-Wall', '-Wextra', '-Werror', '-pedantic'];

const SUITES = [
  {
    name: 'stm32h7_core',
    includes: ['firmware/stm32h7/Core/Inc'],
    sources: [
      'firmware/stm32h7/test/test_core.c',
      'firmware/stm32h7/Core/Src/parking_core.c',
      'firmware/stm32h7/Core/Src/uart_ndjson.c',
    ],
  },
  {
    name: 'stm32h7_servo_calibration',
    includes: ['firmware/stm32h7/Core/Inc'],
    sources: ['firmware/stm32h7/test/test_servo_calibration.c'],
  },
  {
    name: 'esp32_s3_gateway',
    includes: ['firmware/esp32-s3-gateway/main'],
    sources: [
      'firmware/esp32-s3-gateway/test/test_gateway.c',
      'firmware/esp32-s3-gateway/main/gateway_core.c',
      'firmware/esp32-s3-gateway/main/uart_ndjson.c',
      'firmware/esp32-s3-gateway/main/parking_core.c',
    ],
  },
  {
    name: 'esp32_cam_p4',
    includes: ['firmware/esp32-cam/main', 'firmware/esp32-p4-chatbot/main'],
    sources: [
      'firmware/test/test_cam_p4.c',
      'firmware/esp32-cam/main/cam_core.c',
      'firmware/esp32-p4-chatbot/main/chatbot_core.c',
    ],
  },
  {
    name: 'esp32_cam_health',
    includes: ['firmware/esp32-cam/main'],
    sources: [
      'firmware/esp32-cam/test/test_cam_health.c',
      'firmware/esp32-cam/main/cam_health.c',
    ],
  },
  {
    name: 'esp32_p4_chat',
    includes: ['firmware/esp32-p4-chatbot/main'],
    sources: [
      'firmware/test/test_p4_chat.c',
      'firmware/esp32-p4-chatbot/main/chatbot_core.c',
      'firmware/esp32-p4-chatbot/main/chatbot_intent.c',
      'firmware/esp32-p4-chatbot/main/chatbot_reply.c',
      'firmware/esp32-p4-chatbot/main/chatbot_parse.c',
    ],
  },
  {
    // The portable half of the P4 <-> S3 link: JSON in, JSON out, no IDF.
    name: 'esp32_p4_link',
    includes: ['firmware/esp32-p4-chatbot-2/main'],
    sources: [
      'firmware/test/test_p4_link.c',
      'firmware/esp32-p4-chatbot-2/main/p4_ctx_link.c',
    ],
  },
  {
    // Chon Wi-Fi 2 mang uu tien: thuan C, dung chung cho esp32-cam va
    // esp32-s3-gateway. Ca dung SSID "." (mot ky tu) nam o day.
    name: 'wifi_select',
    includes: ['firmware/shared'],
    sources: ['firmware/test/test_wifi_select.c', 'firmware/shared/wifi_select.c'],
  },
];

let failed = false;

/**
 * gcc/clang gan nhu luon can thu muc `bin` cua chinh no trong `PATH` de tim
 * `cc1`, `as`, `collect2`. Tren Windows nguoi dung hay dat `CC` tro thang toi
 * `...\mingw64\bin\gcc.exe` vi gcc khong co san trong `PATH` — khi do goi
 * dung duong dan van that bai. Them thu muc chua compiler vao `PATH` cua tien
 * trinh con de ca hai cach deu chay duoc.
 */
function compilerEnv(cc) {
  const env = { ...process.env };
  if (!cc.includes('/') && !cc.includes('\\')) return env;

  const dir = dirname(cc);
  if (!existsSync(dir)) return env;

  const key = process.platform === 'win32' ? 'Path' : 'PATH';
  const current = env[key] ?? env.PATH ?? '';
  env[key] = current ? `${dir}${delimiter}${current}` : dir;
  if (key === 'Path') env.PATH = env[key];
  return env;
}

const CHILD_ENV = compilerEnv(CC);

for (const suite of SUITES) {
  console.log(`=== ${suite.name} ===`);
  const binary = join(OUT_DIR, suite.name + (process.platform === 'win32' ? '.exe' : ''));
  const args = [
    ...CFLAGS,
    ...suite.includes.map((inc) => `-I${join(ROOT, inc)}`),
    ...suite.sources.map((src) => join(ROOT, src)),
    '-o',
    binary,
  ];

  try {
    execFileSync(CC, args, { stdio: 'inherit', env: CHILD_ENV });
  } catch (err) {
    // Phan biet "khong tim thay compiler" voi "bien dich loi". Truoc day ca hai
    // deu in cung mot dong "[FAIL] build error", nen khi may thieu gcc tren PATH
    // bao loi trong nhu mot loi source C va rat kho lan ra nguyen nhan that.
    const code = err?.code;
    if (code === 'ENOENT') {
      console.log(
        `[FAIL] ${suite.name}: khong tim thay compiler "${CC}". ` +
          'Cai gcc/clang hoac dat bien moi truong CC tro toi duong dan day du.'
      );
    } else {
      // stdio 'inherit' => chan doan cua compiler da in thang ra terminal o tren.
      // Khong lap lai command line (dai va khong giup gi), chi noi suite nao hong.
      console.log(`[FAIL] ${suite.name}: bien dich loi (xem chan doan cua compiler o tren).`);
    }
    failed = true;
    continue;
  }

  try {
    execFileSync(binary, { stdio: 'inherit', env: CHILD_ENV });
  } catch {
    // stdio 'inherit' nghia la test binary da tu in ra cac dong fail cua no;
    // dong duoi day chi de noi ro suite nao tra exit code khac 0.
    console.log(`[FAIL] ${suite.name}: co test that bai (xem cac dong [FAIL] o tren).`);
    failed = true;
  }
  console.log();
}

if (failed) {
  console.log('[FAIL] co suite bi loi.');
  process.exit(1);
}
console.log('[OK] tat ca suite firmware pass.');
