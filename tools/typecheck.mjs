#!/usr/bin/env node
/**
 * Chay `typecheck` (tsc --noEmit) cho tung workspace project, khong qua pnpm.
 *
 * VI SAO CAN: tren may Windows nay, `pnpm -r typecheck` goi `tsc` nhung PATH ma
 * pnpm dung cho script con khong co `node_modules/.bin`, nen tsc bao "not
 * recognized" — trong khi `packages/<pkg>/node_modules/.bin/tsc.CMD` ton tai
 * that. Loi nay nam o moi truong shell, khong phai o repo, va no chan luon
 * `pnpm check` (CI thi khong bi anh huong vi PATH sach).
 *
 * Script nay doc `workspaces` trong package.json, tim project nao co script
 * `typecheck`, roi chay bang `tsc` CUC BO cua chinh project do. Khong co
 * node_modules cua project thi bo qua va bao ro.
 */

import { execFileSync } from 'node:child_process';
import { existsSync, readdirSync, readFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const IS_WIN = process.platform === 'win32';

/** Mo rong glob don gian: `apps/*`, `packages/*`, `services/*`, `tools/*`. */
function expandWorkspaces(patterns) {
  const dirs = [];
  for (const pattern of patterns) {
    if (!pattern.includes('*')) {
      if (existsSync(join(ROOT, pattern, 'package.json'))) dirs.push(pattern);
      continue;
    }
    const base = pattern.slice(0, pattern.indexOf('*')).replace(/\/$/, '');
    const baseDir = join(ROOT, base);
    if (!existsSync(baseDir)) continue;
    for (const entry of readdirSync(baseDir, { withFileTypes: true })) {
      if (!entry.isDirectory()) continue;
      const rel = `${base}/${entry.name}`;
      if (existsSync(join(ROOT, rel, 'package.json'))) dirs.push(rel);
    }
  }
  return dirs;
}

/** Doc glob workspace tu `pnpm-workspace.yaml` (nguon duy nhat cua repo nay). */
function workspacePatterns() {
  const yamlPath = join(ROOT, 'pnpm-workspace.yaml');
  if (existsSync(yamlPath)) {
    const patterns = [];
    for (const line of readFileSync(yamlPath, 'utf8').split(/\r?\n/)) {
      // Dang `  - "apps/*"` hoac `  - apps/*`.
      const m = line.match(/^\s*-\s*["']?([^"'#]+?)["']?\s*$/);
      if (m) patterns.push(m[1].trim());
    }
    if (patterns.length > 0) return patterns;
  }
  const rootPkg = JSON.parse(readFileSync(join(ROOT, 'package.json'), 'utf8'));
  return Array.isArray(rootPkg.workspaces)
    ? rootPkg.workspaces
    : (rootPkg.workspaces?.packages ?? []);
}

const projects = expandWorkspaces(workspacePatterns());
let ran = 0;
let skipped = 0;
const failures = [];

for (const dir of projects) {
  const pkgPath = join(ROOT, dir, 'package.json');
  const pkg = JSON.parse(readFileSync(pkgPath, 'utf8'));
  if (!pkg.scripts?.typecheck) continue;

  const localTsc = join(ROOT, dir, 'node_modules', 'typescript', 'bin', 'tsc');
  const localTscJs = join(ROOT, dir, 'node_modules', 'typescript', 'lib', 'tsc.js');

  if (!existsSync(localTsc) && !existsSync(localTscJs)) {
    console.log(`[bo qua] ${pkg.name} — chua cai node_modules`);
    skipped += 1;
    continue;
  }

  // Goi bang `node <tsc.js>` thay vi shim .bin: khong phu thuoc PATH, va cung
  // mot duong chay tren Windows lan Linux.
  const tscEntry = existsSync(localTscJs) ? localTscJs : localTsc;
  console.log(`\n=== ${pkg.name} (${dir}) ===`);
  try {
    execFileSync(process.execPath, [tscEntry, '--noEmit', '-p', 'tsconfig.json'], {
      cwd: join(ROOT, dir),
      stdio: 'inherit',
    });
    ran += 1;
  } catch {
    failures.push(pkg.name);
  }
}

console.log(`\n[typecheck] ${ran} project PASS${skipped ? `, ${skipped} bo qua` : ''}`);
if (failures.length > 0) {
  console.error(`[typecheck] FAIL: ${failures.join(', ')}`);
  process.exit(1);
}
