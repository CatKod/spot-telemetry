import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import {
  startTestSupabase,
  type TestSupabase,
} from '../../../tools/test-utils/index.ts';
import { createServerClient } from '@spot-telemetry/supabase-client';
import { TOOLS, getTool, listToolsPayload, type ToolContext } from '../src/tools.ts';

let db: TestSupabase;

before(async () => {
  db = await startTestSupabase();
});

after(async () => {
  await db.close();
});

function seed() {
  db.tables.set('parking_slots', [
    { slot_number: 1, row_group: 1, status: 'FREE', is_locked: false, updated_at: '2026-12-08T08:00:00Z' },
    { slot_number: 2, row_group: 1, status: 'OCCUPIED', is_locked: false, updated_at: '2026-12-08T08:00:00Z' },
    { slot_number: 3, row_group: 1, status: 'FREE', is_locked: false, updated_at: '2026-12-08T08:00:00Z' },
    { slot_number: 4, row_group: 1, status: 'FREE', is_locked: false, updated_at: '2026-12-08T08:00:00Z' },
    { slot_number: 5, row_group: 1, status: 'FREE', is_locked: false, updated_at: '2026-12-08T08:00:00Z' },
    { slot_number: 6, row_group: 2, status: 'OCCUPIED', is_locked: false, updated_at: '2026-12-08T08:00:00Z' },
    { slot_number: 7, row_group: 2, status: 'FREE', is_locked: false, updated_at: '2026-12-08T08:00:00Z' },
    { slot_number: 8, row_group: 2, status: 'FREE', is_locked: false, updated_at: '2026-12-08T08:00:00Z' },
    { slot_number: 9, row_group: 2, status: 'MAINTENANCE', is_locked: true, updated_at: '2026-12-08T08:00:00Z' },
    { slot_number: 10, row_group: 2, status: 'FREE', is_locked: false, updated_at: '2026-12-08T08:00:00Z' },
  ]);
  db.tables.set('parking_sessions', [
    {
      id: '11111111-1111-4111-8111-111111111111',
      rfid_uid: 'A1B2C3D4',
      plate_in: '51A12345',
      plate_out: null,
      plate_verified: true,
      status: 'ACTIVE',
      time_in: '2026-12-08T08:00:00Z',
      time_out: null,
      fee_amount: 0,
    },
    {
      id: '22222222-2222-4222-8222-222222222222',
      rfid_uid: 'B2C3D4E5',
      plate_in: '51B98765',
      plate_out: null,
      plate_verified: false,
      status: 'ACTIVE',
      time_in: '2026-12-08T07:00:00Z',
      time_out: null,
      fee_amount: 0,
    },
  ]);
  db.tables.set('gate_events', [
    {
      id: 1,
      direction: 'IN',
      rfid_uid: 'A1B2C3D4',
      detected_plate: '51A12345',
      matched_session_id: null,
      action_taken: 'OPENED_AUTO',
      image_url: null,
      created_at: '2026-12-08T08:00:00Z',
    },
  ]);
  db.tables.set('device_status', [
    { device_id: 'esp32-s3', is_online: true, rssi: -50, uptime_sec: 100, last_error: null, last_seen: '2026-12-08T08:00:00Z' },
    { device_id: 'stm32h7', is_online: true, rssi: -50, uptime_sec: 100, last_error: null, last_seen: '2026-12-08T08:00:00Z' },
    { device_id: 'esp32-cam', is_online: false, rssi: -60, uptime_sec: 10, last_error: 'timeout', last_seen: '2026-12-08T07:50:00Z' },
    { device_id: 'esp32-p4', is_online: true, rssi: -50, uptime_sec: 100, last_error: null, last_seen: '2026-12-08T08:00:00Z' },
  ]);
}

function makeCtx(overrides: Partial<ToolContext> = {}): ToolContext {
  return {
    client: createServerClient({ url: db.url, key: db.serviceRoleKey }),
    publisher: { publish: async () => {} },
    ...overrides,
  };
}

test('contract: 5 tool dung ten trong contracts/mcp-tools/tools.json', async () => {
  const { readFile } = await import('node:fs/promises');
  const path = new URL('../../../contracts/mcp-tools/tools.json', import.meta.url);
  const contract = JSON.parse(await readFile(path, 'utf8')) as {
    tools: Array<{ name: string; inputSchema: unknown; outputSchema: unknown }>;
  };
  const contractNames = contract.tools.map((t) => t.name).sort();
  const implNames = TOOLS.map((t) => t.name).sort();
  assert.deepEqual(implNames, contractNames);
});

test('get_parking_status: tra 10 o, dem free, full=false', async () => {
  seed();
  const tool = getTool('get_parking_status')!;
  const out = (await tool.handler({}, makeCtx())) as {
    free_count: number;
    total_slots: number;
    full: boolean;
    slots: unknown[];
  };
  // FREE o 1,3,4,5,7,8,10 = 7 (o 9 MAINTENANCE khong tinh free)
  assert.equal(out.total_slots, 10);
  assert.equal(out.free_count, 7);
  assert.equal(out.full, false);
  assert.equal(out.slots.length, 10);
});

test('get_active_sessions: loc theo bien so, tinh duration_minutes', async () => {
  seed();
  const tool = getTool('get_active_sessions')!;
  const out = (await tool.handler({ plate: '51a12345' }, makeCtx())) as {
    count: number;
    sessions: Array<{ plate_in: string; duration_minutes: number | null }>;
  };
  assert.equal(out.count, 1);
  assert.equal(out.sessions[0]?.plate_in, '51A12345');
  assert.ok(typeof out.sessions[0]?.duration_minutes === 'number');
});

test('get_active_sessions: limit mac dinh 50', async () => {
  seed();
  const tool = getTool('get_active_sessions')!;
  const out = (await tool.handler({}, makeCtx())) as { count: number };
  assert.equal(out.count, 2);
});

test('get_gate_events: loc theo direction', async () => {
  seed();
  const tool = getTool('get_gate_events')!;
  const out = (await tool.handler({ direction: 'OUT' }, makeCtx())) as { count: number };
  assert.equal(out.count, 0);
  const out2 = (await tool.handler({ direction: 'IN' }, makeCtx())) as { count: number };
  assert.equal(out2.count, 1);
});

test('get_device_health: all_online=false khi 1 node offline', async () => {
  seed();
  const tool = getTool('get_device_health')!;
  const out = (await tool.handler({}, makeCtx())) as {
    count: number;
    all_online: boolean;
    devices: Array<{ device_id: string; is_online: boolean }>;
  };
  assert.equal(out.count, 4);
  assert.equal(out.all_online, false);
  assert.equal(out.devices.find((d) => d.device_id === 'esp32-cam')?.is_online, false);
});

test('control_gate_servo: OVERRIDE_ALLOW thieu session_id -> rejected', async () => {
  seed();
  const tool = getTool('control_gate_servo')!;
  const out = (await tool.handler({ action: 'OVERRIDE_ALLOW' }, makeCtx())) as {
    accepted: boolean;
    reason: string;
  };
  assert.equal(out.accepted, false);
  assert.match(out.reason, /session_id/);
});

test('control_gate_servo: thieu quyen Admin -> rejected', async () => {
  seed();
  const tool = getTool('control_gate_servo')!;
  const ctx = makeCtx({ adminToken: 'secret', callerToken: 'wrong' });
  const out = (await tool.handler({ action: 'OPEN_SERVO' }, ctx)) as {
    accepted: boolean;
    reason: string;
  };
  assert.equal(out.accepted, false);
  assert.match(out.reason, /quyen Admin/);
});

test('control_gate_servo: dung quyen -> publish lenh', async () => {
  seed();
  const published: unknown[] = [];
  const tool = getTool('control_gate_servo')!;
  const ctx = makeCtx({
    adminToken: 'secret',
    callerToken: 'secret',
    publisher: { publish: async (cmd) => { published.push(cmd); } },
  });
  const out = (await tool.handler(
    { action: 'OVERRIDE_ALLOW', session_id: '11111111-1111-4111-8111-111111111111', issued_by: 'admin-1' },
    ctx
  )) as { accepted: boolean; command_id: string; reason: string | null };
  assert.equal(out.accepted, true);
  assert.equal(out.reason, null);
  assert.equal(published.length, 1);
  assert.equal((published[0] as { issued_by: string }).issued_by, 'admin-1');
});

test('listToolsPayload: tra 5 tool kem annotations', () => {
  const payload = listToolsPayload();
  assert.equal(payload.tools.length, 5);
  for (const tool of payload.tools) {
    assert.equal(typeof tool.name, 'string');
    assert.equal(typeof tool.description, 'string');
    assert.equal(typeof tool.inputSchema, 'object');
    assert.equal(typeof tool.outputSchema, 'object');
    assert.equal(typeof tool.annotations.readOnlyHint, 'boolean');
  }
});
