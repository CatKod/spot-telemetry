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
import { dirname, join, resolve } from 'node:path';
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
];

let failed = false;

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
    execFileSync(CC, args, { stdio: 'inherit' });
  } catch {
    console.log(`[FAIL] ${suite.name}: build error`);
    failed = true;
    continue;
  }

  try {
    execFileSync(binary, { stdio: 'inherit' });
  } catch {
    failed = true;
  }
  console.log();
}

if (failed) {
  console.log('[FAIL] co suite bi loi.');
  process.exit(1);
}
console.log('[OK] tat ca suite firmware pass.');
