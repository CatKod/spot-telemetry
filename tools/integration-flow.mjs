#!/usr/bin/env node
/**
 * @file integration-flow.mjs
 * @brief Kiem thu tich hop End-to-End cho ca 5 luong cua SPEC.md, chay hoan
 *        toan in-process (broker + PostgREST gia lap + bridge thật + worker thật).
 *
 *   node tools/integration-flow.mjs
 *
 * Vi sao khong dung mock-server roi curl: mot script goi curl chi chung minh
 * "service tra 200". No khong chung minh duoc `slots/state` den duoc bang DB,
 * khong chung minh `gate/command` den duoc firmware, va khong chung minh
 * `control_gate_servo` that su publish len MQTT. O day moi luong di qua dung
 * code production cua tung tang:
 *
 *   Luong 1: frame `slots` (H7) -> bridge -> parking_slots -> worker get_parking_status
 *   Luong 2: frame `rfid`  (H7) -> bridge -> parking_sessions + gate_events
 *   Luong 3: worker control_gate_servo -> gate/command -> (S3 se nhan) -> cmd sang H7
 *   Luong 4: ctx S3->P4 + tool_req/tool_res qua s3-p4 contract
 *   Luong 5: heartbeat -> device_status -> worker get_device_health
 *
 * Moi buoc assert tren DU LIEU THAT trong DB va tren PAYLOAD THAT di qua
 * broker, khong assert tren log hay tren "khong nem exception".
 */

import assert from 'node:assert/strict';
import { createRequire } from 'node:module';
import { startTestBroker, startTestSupabase } from './test-utils/index.ts';
import { MqttBridge } from '../services/mqtt-bridge/src/index.ts';
import worker from '../services/mcp-worker/src/index.ts';
import { TOOLS, getTool } from '../services/mcp-worker/src/tools.ts';
import { createServerClient } from '../packages/supabase-client/src/index.ts';
import { readFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

/* `mqtt` la dependency cua services/mqtt-bridge, khong phai cua root, nen import
 * tran se khong resolve tu tools/. Lay dung ban ma bridge dung. */
const requireFromBridge = createRequire(
  new URL('../services/mqtt-bridge/package.json', import.meta.url)
);
const mqtt = requireFromBridge('mqtt');

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const PREFIX = 'spot-telemetry';
const ADMIN_TOKEN = 'test-admin-token';

let passed = 0;
let failed = 0;

function ok(name, cond, detail) {
  if (cond) {
    passed++;
    console.log(`  [ok]   ${name}`);
  } else {
    failed++;
    console.log(`  [FAIL] ${name}${detail === undefined ? '' : ` — ${detail}`}`);
  }
}

function section(title) {
  console.log(`\n=== ${title} ===`);
}

const waitMs = (ms) => new Promise((r) => setTimeout(r, ms));

/** Cho toi khi `fn()` tra truthy, hoac het gio. */
async function until(fn, timeoutMs = 4000, stepMs = 25) {
  const deadline = Date.now() + timeoutMs;
  while (Date.now() < deadline) {
    const v = await fn();
    if (v) return v;
    await waitMs(stepMs);
  }
  return null;
}

// ---------------------------------------------------------------------------
// Dung moi thu
// ---------------------------------------------------------------------------

const broker = await startTestBroker();
const db = await startTestSupabase();

function seed() {
  db.tables.clear();
  db.tables.set('rfid_cards', [
    { uid: 'A1B2C3D4', label: 'The 1', default_plate: '51A12345', is_master: false, is_active: true },
    { uid: 'DEADBEEF', label: 'Master', default_plate: null, is_master: true, is_active: true },
  ]);
  db.tables.set(
    'parking_slots',
    Array.from({ length: 10 }, (_, i) => ({
      slot_number: i + 1,
      row_group: i < 5 ? 1 : 2,
      status: 'FREE',
      is_locked: false,
    }))
  );
  db.tables.set('parking_sessions', []);
  db.tables.set('gate_events', []);
  db.tables.set('device_status', []);
}

seed();

const client = createServerClient({ url: db.url, key: db.serviceRoleKey });

const bridge = new MqttBridge({
  mqttUrl: broker.url,
  topicPrefix: PREFIX,
  client,
  log: () => {},
});
await bridge.start();

/** Subscriber theo doi moi topic, de assert tren payload that. */
const listener = mqtt.connect(broker.url, { clientId: 'it-listener' });
await new Promise((r) => listener.once('connect', r));

const seen = new Map();
listener.on('message', (topic, payload) => {
  const prev = seen.get(topic) ?? [];
  prev.push(payload.toString('utf8'));
  seen.set(topic, prev);
});
await new Promise((r) =>
  listener.subscribe(
    [`${PREFIX}/slots/state`, `${PREFIX}/gate/event`, `${PREFIX}/gate/command`, `${PREFIX}/devices/heartbeat`],
    () => r()
  )
);

function publish(topic, obj) {
  return new Promise((res, rej) =>
    listener.publish(`${PREFIX}/${topic}`, JSON.stringify(obj), { qos: 1 }, (err) =>
      err ? rej(err) : res()
    )
  );
}

function lastPayload(topic) {
  const arr = seen.get(`${PREFIX}/${topic}`);
  return arr && arr.length ? JSON.parse(arr[arr.length - 1]) : null;
}

/** Goi mot tool cua mcp-worker qua handler that (khong qua HTTP, cung code). */
async function callTool(name, args, opts = {}) {
  const tool = getTool(name);
  assert.ok(tool, `tool ${name} khong ton tai`);
  return tool.handler(args, {
    client,
    adminToken: ADMIN_TOKEN,
    callerToken: opts.callerToken ?? ADMIN_TOKEN,
    publisher: {
      async publish(cmd) {
        listener.publish(`${PREFIX}/gate/command`, JSON.stringify(cmd), { qos: 1 });
      },
    },
  });
}

/** Goi worker qua HTTP that, de kiem luon lop fetch/JSON-RPC. */
async function workerRpc(body, headers = {}) {
  const req = new Request('https://mcp.test/mcp', {
    method: 'POST',
    headers: {
      'content-type': 'application/json',
      accept: 'application/json, text/event-stream',
      authorization: `Bearer ${ADMIN_TOKEN}`,
      ...headers,
    },
    body: JSON.stringify(body),
  });
  const res = await worker.fetch(req, {
    SUPABASE_URL: db.url,
    SUPABASE_SERVICE_ROLE_KEY: db.serviceRoleKey,
    ADMIN_TOKEN,
    MQTT_TOPIC_PREFIX: PREFIX,
  });
  const text = await res.text();
  let json = null;
  try {
    json = JSON.parse(text);
  } catch {
    // SSE: lay dong `data: {...}` cuoi cung.
    const line = text
      .split('\n')
      .filter((l) => l.startsWith('data:'))
      .pop();
    if (line) json = JSON.parse(line.slice(5).trim());
  }
  return { status: res.status, json, text };
}

// ---------------------------------------------------------------------------
// Luong 1 — 10 o do: slots -> MQTT -> bridge -> DB -> worker
// ---------------------------------------------------------------------------
section('Luong 1: slots/state -> bridge -> parking_slots -> get_parking_status');

const MASK_1 = '0010100000'; // o 3 va o 5 co xe
const FREE_1 = 8;
await publish('slots/state', {
  ts: Math.floor(Date.now() / 1000),
  free_count: FREE_1,
  full: false,
  slots: Array.from({ length: 10 }, (_, i) => ({
    slot: i + 1,
    occupied: MASK_1[i] === '1',
  })),
});

const slotsApplied = await until(() => db.tables.get('parking_slots')?.some((s) => s.status === 'OCCUPIED'));
ok('bridge upsert parking_slots', Boolean(slotsApplied));

const slotRows = db.tables.get('parking_slots') ?? [];
ok('bang co dung 10 o', slotRows.length === 10, `co ${slotRows.length}`);
ok('o 3 OCCUPIED', slotRows.find((s) => s.slot_number === 3)?.status === 'OCCUPIED');
ok('o 5 OCCUPIED', slotRows.find((s) => s.slot_number === 5)?.status === 'OCCUPIED');
ok('o 1 FREE', slotRows.find((s) => s.slot_number === 1)?.status === 'FREE');

const status = await callTool('get_parking_status', {});
ok('worker get_parking_status: 10 o', status.slots?.length === 10, `co ${status.slots?.length}`);
ok('worker dem free = 8', status.free_count === 8, `free_count=${status.free_count}`);
ok('worker full = false', status.full === false);

// ---------------------------------------------------------------------------
// Luong 2 — Nghiep vu cong: rfid -> session + gate_event
// ---------------------------------------------------------------------------
section('Luong 2: gate/event -> parking_sessions + gate_events');

const T0 = Math.floor(Date.now() / 1000);
await publish('gate/event', {
  ts: T0,
  direction: 'IN',
  rfid_uid: 'A1B2C3D4',
  plate: '51A12345',
  plate_confidence: 0.93,
  action_taken: 'OPENED_AUTO',
  image_url: null,
  session_id: null,
});

const session = await until(() => db.tables.get('parking_sessions')?.find((s) => s.status === 'ACTIVE'));
ok('tao parking_session ACTIVE', Boolean(session));
ok('session gan dung the', session?.rfid_uid === 'A1B2C3D4', session?.rfid_uid);
ok('session luu bien so vao', session?.plate_in === '51A12345', session?.plate_in);

const evIn = await until(() => db.tables.get('gate_events')?.find((e) => e.direction === 'IN'));
ok('ghi gate_events IN', Boolean(evIn));
ok('action_taken = OPENED_AUTO', evIn?.action_taken === 'OPENED_AUTO', evIn?.action_taken);
ok('gate_event tro ve session', evIn?.matched_session_id === session?.id);

const sessionsTool = await callTool('get_active_sessions', {});
ok('worker get_active_sessions thay phien', sessionsTool.sessions?.length >= 1, `co ${sessionsTool.sessions?.length}`);

// Xe ra: OCR khop -> dong session
await publish('gate/event', {
  ts: T0 + 600,
  direction: 'OUT',
  rfid_uid: 'A1B2C3D4',
  plate: '51A12345',
  plate_confidence: 0.95,
  action_taken: 'OPENED_AUTO',
  image_url: null,
  session_id: session.id,
});

const closed = await until(() =>
  db.tables.get('parking_sessions')?.find((s) => s.id === session.id && s.status === 'COMPLETED')
);
ok('xe ra dong phien -> COMPLETED', Boolean(closed));
ok('ghi gio ra', Boolean(closed?.time_out));

const evOut = await until(() => db.tables.get('gate_events')?.find((e) => e.direction === 'OUT'));
ok('ghi gate_events OUT', Boolean(evOut));

// ---------------------------------------------------------------------------
// Luong 3 — Dieu khien tu xa: worker -> gate/command -> (S3) -> cmd H7
// ---------------------------------------------------------------------------
section('Luong 3: control_gate_servo -> gate/command -> firmware cmd');

const before = (seen.get(`${PREFIX}/gate/command`) ?? []).length;
const cmdResult = await callTool('control_gate_servo', { action: 'OPEN_SERVO', issued_by: 'it-test' });
ok('worker chap nhan lenh', cmdResult.accepted === true, JSON.stringify(cmdResult));
ok('tra ve command_id', typeof cmdResult.command_id === 'string' && cmdResult.command_id.length > 0);

const gotCmd = await until(() => (seen.get(`${PREFIX}/gate/command`) ?? []).length > before);
ok('lenh den duoc MQTT gate/command', Boolean(gotCmd));

const cmdPayload = lastPayload('gate/command');
ok('action = OPEN_SERVO', cmdPayload?.action === 'OPEN_SERVO', cmdPayload?.action);
ok('command_id khop', cmdPayload?.command_id === cmdResult.command_id);

// Lenh pha hu phai bi tu choi khi thieu token admin.
const rejected = await callTool('control_gate_servo', { action: 'OPEN_SERVO' }, { callerToken: 'sai-token' });
ok('thieu quyen Admin -> rejected', rejected.accepted === false, JSON.stringify(rejected));

// OVERRIDE_ALLOW thieu session_id phai bi tu choi (contract mcp-tools).
const noSession = await callTool('control_gate_servo', { action: 'OVERRIDE_ALLOW' });
ok('OVERRIDE_ALLOW thieu session_id -> rejected', noSession.accepted === false);

// Kiem lop HTTP that cua worker: tools/list phai tra dung 5 tool.
const listRes = await workerRpc({ jsonrpc: '2.0', id: 1, method: 'tools/list' });
ok('worker HTTP tools/list tra 200', listRes.status === 200, `status ${listRes.status}`);
const toolNames = (listRes.json?.result?.tools ?? []).map((t) => t.name).sort();
ok('worker HTTP liet ke 5 tool', toolNames.length === 5, toolNames.join(','));

// ---------------------------------------------------------------------------
// Luong 4 — Chatbot P4: ctx + tool_req/tool_res theo contract s3-p4
// ---------------------------------------------------------------------------
section('Luong 4: ctx S3->P4 + tool_req/tool_res (contract s3-p4)');

// Validate bang chinh JSON Schema cua contract, khong tu dinh nghia lai.
const Ajv = (await import('ajv/dist/2020.js')).default;
const ajv = new Ajv({ strict: false });
const s3p4Schema = JSON.parse(
  readFileSync(join(ROOT, 'contracts/uart-protocol/s3-p4.schema.json'), 'utf8')
);
const validateS3P4 = ajv.compile(s3p4Schema);

const ctxFrame = {
  type: 'ctx',
  free: 8,
  occupied: [3, 5],
  gate: 'CLOSED',
  ts: Math.floor(Date.now() / 1000),
};
ok('ctx hop le schema', validateS3P4(ctxFrame), JSON.stringify(validateS3P4.errors));

const toolReq = { type: 'tool_req', tool: 'GET_SLOTS', arg: null, req_id: 't_0001' };
ok('tool_req hop le schema', validateS3P4(toolReq), JSON.stringify(validateS3P4.errors));

const toolRes = { type: 'tool_res', req_id: 't_0001', ok: true, data: { free: 8 } };
ok('tool_res hop le schema', validateS3P4(toolRes), JSON.stringify(validateS3P4.errors));

// `gate` chi duoc OPEN/CLOSED — day la cho ban truoc gui "FULL" va sai schema.
const badGate = { ...ctxFrame, gate: 'FULL' };
ok('ctx gate="FULL" bi schema tu choi', validateS3P4(badGate) === false);

// So lieu P4 hien thi phai khop so lieu trong DB (mot nguon su that).
const p4Status = await callTool('get_parking_status', {});
ok('P4 free khop DB', ctxFrame.free === p4Status.free_count, `ctx=${ctxFrame.free} db=${p4Status.free_count}`);
const occupiedFromDb = p4Status.slots.filter((s) => s.status === 'OCCUPIED').map((s) => s.slot_number);
ok('P4 occupied khop DB', JSON.stringify(occupiedFromDb) === JSON.stringify(ctxFrame.occupied),
  `ctx=${JSON.stringify(ctxFrame.occupied)} db=${JSON.stringify(occupiedFromDb)}`);

// ---------------------------------------------------------------------------
// Luong 5 — Heartbeat -> device_status -> get_device_health
// ---------------------------------------------------------------------------
section('Luong 5: devices/heartbeat -> device_status -> get_device_health');

const nodesOk = {
  'esp32-s3': { online: true, uptime_sec: 3600, last_error: null },
  stm32h7: { online: true, uptime_sec: 3500, last_error: null },
  'esp32-cam': { online: true, uptime_sec: 3400, last_error: null },
  'esp32-p4': { online: true, uptime_sec: 100, last_error: null },
};
await publish('devices/heartbeat', { ts: Math.floor(Date.now() / 1000), gateway_rssi: -55, nodes: nodesOk });

const rowsOk = await until(() => {
  const rows = db.tables.get('device_status');
  return rows && rows.length === 4 ? rows : null;
});
ok('bridge upsert 4 node', Boolean(rowsOk), `co ${db.tables.get('device_status')?.length}`);

// `get_device_health` tra `devices` (mang) + `count` + `all_online` — khac
// `nodes` (object) cua payload MQTT. Ban test dau tien doc `nodes` nen
// `undefined === 'uart timeout'` va bao loi gia.
const healthOk = await callTool('get_device_health', {});
ok('get_device_health: all_online', healthOk.all_online === true, JSON.stringify(healthOk.devices));
ok('get_device_health: count = 4', healthOk.count === 4, `count=${healthOk.count}`);

// Mot node offline phai lam all_online=false.
await publish('devices/heartbeat', {
  ts: Math.floor(Date.now() / 1000),
  gateway_rssi: -70,
  nodes: { ...nodesOk, 'esp32-cam': { online: false, uptime_sec: 0, last_error: 'uart timeout' } },
});
const sawOffline = await until(async () => {
  const h = await callTool('get_device_health', {});
  return h.all_online === false ? h : null;
});
ok('node offline -> all_online=false', Boolean(sawOffline));
const camNode = sawOffline?.devices?.find((d) => d.device_id === 'esp32-cam');
ok('ghi last_error cua node offline', camNode?.last_error === 'uart timeout',
  JSON.stringify(camNode));

// ---------------------------------------------------------------------------
// Hop dong giua cac tang
// ---------------------------------------------------------------------------
section('Hop dong: tools.json <-> TOOLS cua worker');

const toolsJson = JSON.parse(readFileSync(join(ROOT, 'contracts/mcp-tools/tools.json'), 'utf8'));
const declared = (toolsJson.tools ?? []).map((t) => t.name).sort();
const implemented = TOOLS.map((t) => t.name).sort();
ok('contract va worker cung danh sach tool', JSON.stringify(declared) === JSON.stringify(implemented),
  `contract=${declared.join(',')} worker=${implemented.join(',')}`);

// ---------------------------------------------------------------------------
// Don dep
// ---------------------------------------------------------------------------
await bridge.stop();
await new Promise((r) => listener.end(false, {}, r));
await broker.close();
await db.close();

console.log(`\n${passed} passed, ${failed} failed`);
if (failed > 0) {
  console.log('[FAIL] integration-flow co luong that bai');
  process.exit(1);
}
console.log('[OK] ca 5 luong PASS');
