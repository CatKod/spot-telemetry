// Validate every contract artifact:
//   1. all JSON files parse
//   2. all JSON Schema files are themselves valid schemas (ajv compile)
//   3. all $ref inside schemas resolve
//   4. the MQTT / UART sample payloads validate against their schemas
//
// Run: node tools/validate-contracts.mjs
import { readFileSync, readdirSync, existsSync } from 'node:fs';
import { join, extname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Ajv2020 } from 'ajv/dist/2020.js';
import addFormats from 'ajv-formats';

const ROOT = fileURLToPath(new URL('..', import.meta.url));

const errors = [];

// Each schema carries its own $id, so every compile gets a fresh Ajv instance
// to avoid "schema with key or id ... already exists" on re-registration.
const makeAjv = () => {
  const a = new Ajv2020({ allErrors: true, strict: false });
  addFormats(a);
  return a;
};

// ---------------------------------------------------------------- discover
function walk(dir, out = []) {
  if (!existsSync(dir)) return out;
  for (const entry of readdirSync(dir, { withFileTypes: true })) {
    const p = join(dir, entry.name);
    if (entry.isDirectory()) walk(p, out);
    else if (extname(entry.name) === '.json') out.push(p);
  }
  return out;
}

const jsonFiles = [
  ...walk(join(ROOT, 'contracts')),
  ...walk(join(ROOT, 'packages')),
];
if (jsonFiles.length === 0) {
  console.error('FAIL: no .json files found under contracts/');
  process.exit(1);
}

// ---------------------------------------------------------------- 1. parse
const parsed = new Map();
for (const f of jsonFiles) {
  try {
    parsed.set(f, JSON.parse(readFileSync(f, 'utf8')));
  } catch (err) {
    errors.push(`JSON parse failed: ${rel(f)} -> ${err.message}`);
  }
}
console.log(`parsed ${parsed.size}/${jsonFiles.length} JSON files`);

// ---------------------------------------------------------------- 2+3. schemas
const schemaFiles = [...parsed.entries()].filter(([f, v]) => {
  const isSchema = v && typeof v === 'object' && v.$schema?.includes('json-schema.org');
  return isSchema || f.includes('tools.schema.json');
});

for (const [file, schema] of schemaFiles) {
  try {
    makeAjv().compile(schema);
  } catch (err) {
    errors.push(`schema compile failed: ${rel(file)} -> ${err.message}`);
  }
}
console.log(`compiled ${schemaFiles.length} schema(s)`);

// ---------------------------------------------------------------- 4. samples
const validate = (schemaRel, samples, label) => {
  const sPath = join(ROOT, 'contracts', schemaRel);
  if (!existsSync(sPath)) {
    errors.push(`missing schema for ${label}: ${schemaRel}`);
    return;
  }
  const schema = JSON.parse(readFileSync(sPath, 'utf8'));
  let validateFn;
  try {
    validateFn = makeAjv().compile(schema);
  } catch (err) {
    errors.push(`cannot compile ${schemaRel} -> ${err.message}`);
    return;
  }
  for (const s of samples) {
    if (!validateFn(s)) {
      errors.push(
        `${label} sample invalid: ${JSON.stringify(s)}\n    -> ${validateFn.errors?.map((e) => `${e.instancePath || '/'} ${e.message}`).join('; ')}`
      );
    }
  }
};

validate(
  'mqtt-topics/slots.schema.json',
  [
    { ts: 1702000000, free_count: 6, full: false, slots: Array.from({ length: 10 }, (_, i) => ({ slot: i + 1, occupied: i % 2 === 0, locked: false })) },
  ],
  'slots'
);

validate(
  'mqtt-topics/gate-event.schema.json',
  [
    { ts: 1702000000, direction: 'IN', rfid_uid: 'A1B2C3D4', plate: '51A12345', plate_confidence: 0.91, action_taken: 'OPENED_AUTO', image_url: null, session_id: null },
    { ts: 1702000001, direction: 'OUT', rfid_uid: '', plate: null, plate_confidence: null, action_taken: 'DENIED_MISMATCH', image_url: null, session_id: null },
  ],
  'gate-event'
);

validate(
  'mqtt-topics/gate-command.schema.json',
  [
    { command_id: 'cmd_0001', action: 'OPEN_SERVO', session_id: null, issued_by: 'admin-web', ts: 1702000000 },
    { command_id: 'cmd_0002', action: 'OVERRIDE_ALLOW', session_id: '3f2b1c4d-5e6f-7a8b-9c0d-1e2f3a4b5c6d', issued_by: 'mcp-worker', ts: 1702000000 },
  ],
  'gate-command'
);

validate(
  'mqtt-topics/heartbeat.schema.json',
  [
    { ts: 1702000000, gateway_rssi: -55, nodes: { 'esp32-s3': { online: true, uptime_sec: 3600, last_error: null }, stm32h7: { online: true, uptime_sec: 3500, last_error: null }, 'esp32-cam': { online: false, uptime_sec: 0, last_error: 'uart timeout' }, 'esp32-p4': { online: true, uptime_sec: 100, last_error: null } } },
  ],
  'heartbeat'
);

validate(
  'uart-protocol/h7-to-s3.schema.json',
  [
    { type: 'slots', mask: '1010011000', free: 6 },
    { type: 'gate_trigger', present: true, distance_cm: 45 },
    { type: 'gate_trigger', present: false },
    { type: 'rfid', uid: 'A1B2C3D4', dir: 'IN' },
    { type: 'heartbeat', uptime_sec: 3600, err: null },
  ],
  'h7-to-s3'
);

validate(
  'uart-protocol/s3-to-h7.schema.json',
  [
    { type: 'cmd', servo: 'OPEN', tft_msg: 'WELCOME 51A-12345', tft_color: 'GREEN', hold_ms: 5000, cmd_id: 'cmd_0001' },
    { type: 'cmd', servo: 'CLOSE' },
    { type: 'heartbeat_ack', uptime_sec: 3600 },
  ],
  's3-to-h7'
);

validate(
  'uart-protocol/s3-cam.schema.json',
  [
    { type: 'capture', req_id: 'req_001', flash: false },
    { type: 'ocr_result', req_id: 'req_001', plate: '51A12345', conf: 0.91 },
    { type: 'ocr_error', req_id: 'req_001', error: 'ocr_low_confidence', timeout: false },
  ],
  's3-cam'
);

validate(
  'uart-protocol/s3-p4.schema.json',
  [
    { type: 'ctx', free: 4, occupied: [1, 2, 3, 5, 6, 7], gate: 'CLOSED', ts: 1702000000 },
    { type: 'tool_req', tool: 'GET_SLOTS', arg: null, req_id: 't_001' },
    { type: 'tool_res', req_id: 't_001', ok: true, data: { free: 4 } },
  ],
  's3-p4'
);

// ---------------------------------------------------------------- cross-contract consistency
// MCP tool names must match the names referenced by the gateway schema / docs.
const toolsJson = parsed.get(join(ROOT, 'contracts', 'mcp-tools', 'tools.json'));
if (toolsJson) {
  const names = toolsJson.tools.map((t) => t.name);
  const expected = ['get_parking_status', 'get_active_sessions', 'get_gate_events', 'get_device_health', 'control_gate_servo'];
  for (const n of expected) {
    if (!names.includes(n)) errors.push(`mcp-tools: missing tool "${n}"`);
  }
  if (names.length !== expected.length) {
    errors.push(`mcp-tools: expected ${expected.length} tools, got ${names.length}`);
  }
  // each tool must have an outputSchema
  for (const t of toolsJson.tools) {
    if (!t.outputSchema) errors.push(`mcp-tools: tool "${t.name}" missing outputSchema`);
  }
  console.log(`mcp-tools: ${names.length} tools, all with outputSchema`);
}

// The gate-event enum and the DB enum must agree.
const gateEventSchema = parsed.get(join(ROOT, 'contracts', 'mqtt-topics', 'gate-event.schema.json'));
const dbSql = readFileSync(join(ROOT, 'contracts', 'database', '0001_schema.sql'), 'utf8');
const dbActions = [...dbSql.matchAll(/create type public\.gate_action_taken as enum\s*\(([^)]+)\)/g)]
  .flatMap((m) => m[1].split(',').map((s) => s.trim().replace(/'/g, '')));
const schemaActions = gateEventSchema?.properties?.action_taken?.enum ?? [];
for (const a of schemaActions) {
  if (!dbActions.includes(a)) {
    errors.push(`action_taken "${a}" in gate-event schema but not in DB enum gate_action_taken`);
  }
}
for (const a of dbActions) {
  if (!schemaActions.includes(a)) {
    errors.push(`action_taken "${a}" in DB enum gate_action_taken but not in gate-event schema`);
  }
}
console.log(`action_taken: ${schemaActions.length} values match DB enum`);

// The DB enum device_node_id must match the heartbeat schema node keys.
const hbSchema = parsed.get(join(ROOT, 'contracts', 'mqtt-topics', 'heartbeat.schema.json'));
const dbEnum = [...dbSql.matchAll(/create type public\.device_node_id as enum\s*\(([^)]+)\)/g)]
  .flatMap((m) => m[1].split(',').map((s) => s.trim().replace(/'/g, '')));
const hbNodes = Object.keys(hbSchema?.properties?.nodes?.properties ?? {});
for (const n of hbNodes) {
  if (!dbEnum.includes(n)) errors.push(`heartbeat node "${n}" not in DB enum device_node_id`);
}
for (const n of dbEnum) {
  if (!hbNodes.includes(n)) errors.push(`DB enum device_node_id "${n}" not in heartbeat schema`);
}
console.log(`device_node_id: ${hbNodes.length} nodes match DB enum`);

// ---------------------------------------------------------------- report
function rel(p) {
  return p.replace(ROOT, '').replace(/\\/g, '/');
}

if (errors.length) {
  console.error('\nFAIL');
  for (const e of errors) console.error('  - ' + e);
  process.exit(1);
}
console.log('\nPASS — all contracts valid and mutually consistent');
