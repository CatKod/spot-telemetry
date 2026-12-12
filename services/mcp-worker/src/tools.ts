/**
 * MCP Worker — 5 tool handlers theo `contracts/mcp-tools/tools.json`.
 *
 * Tách logic khai báo tool (pure function, test được không cần Cloudflare
 * runtime) khỏi transport. `src/index.ts` lo phần MCP protocol + Worker fetch.
 */

import type { SupabaseClient } from '@supabase/supabase-js';
import type { Database } from '../../../contracts/database/types.ts';
import { durationMinutes, normalizePlate } from '@spot-telemetry/parking-utils';

type Client = SupabaseClient<Database>;

const T = {
  SLOTS: 'parking_slots',
  SESSIONS: 'parking_sessions',
  EVENTS: 'gate_events',
  DEVICES: 'device_status',
} as const;

/** Publisher lenh cong. Tach interface de test khong can MQTT that. */
export interface CommandPublisher {
  publish: (command: {
    command_id: string;
    action: 'OPEN_SERVO' | 'CLOSE_SERVO' | 'OVERRIDE_ALLOW';
    session_id?: string | null;
    issued_by?: string;
    ts?: number;
  }) => Promise<void>;
}

export interface ToolContext {
  client: Client;
  publisher: CommandPublisher;
  /** Token phai kiem tra cho lenh pha hu (control_gate_servo). */
  adminToken?: string;
  /** Token nguoi goi hien tai (tu header Authorization cua request). */
  callerToken?: string;
}

export interface ToolDefinition {
  name: string;
  description: string;
  inputSchema: Record<string, unknown>;
  outputSchema: Record<string, unknown>;
  annotations: {
    readOnlyHint: boolean;
    destructiveHint: boolean;
    idempotentHint: boolean;
  };
  handler: (args: Record<string, unknown>, ctx: ToolContext) => Promise<unknown>;
}

/** Sinh UUID v4 (Cloudflare Workers co `crypto.randomUUID`). */
function uuid(): string {
  return crypto.randomUUID();
}

const SLOT_SCHEMA = {
  type: 'object',
  required: ['slot_number', 'status', 'is_locked'],
  properties: {
    slot_number: { type: 'integer', minimum: 1, maximum: 10 },
    row_group: { type: 'integer', enum: [1, 2] },
    status: { type: 'string', enum: ['FREE', 'OCCUPIED', 'MAINTENANCE'] },
    is_locked: { type: 'boolean' },
    updated_at: { type: 'string' },
  },
} as const;

const SESSION_SCHEMA = {
  type: 'object',
  required: ['id', 'rfid_uid', 'status', 'time_in'],
  properties: {
    id: { type: 'string', format: 'uuid' },
    rfid_uid: { type: 'string' },
    plate_in: { type: ['string', 'null'] },
    plate_out: { type: ['string', 'null'] },
    plate_verified: { type: 'boolean' },
    status: {
      type: 'string',
      enum: ['ACTIVE', 'COMPLETED', 'ALERT_MISMATCH', 'CANCELLED'],
    },
    time_in: { type: 'string' },
    time_out: { type: ['string', 'null'] },
    fee_amount: { type: 'integer' },
    duration_minutes: {
      type: ['integer', 'null'],
      description: 'So phut da gui, tinh san o server de AI khong phai tu tinh lai.',
    },
  },
} as const;

const GATE_EVENT_SCHEMA = {
  type: 'object',
  required: ['id', 'direction', 'action_taken', 'created_at'],
  properties: {
    id: { type: 'integer' },
    direction: { type: 'string', enum: ['IN', 'OUT'] },
    rfid_uid: { type: ['string', 'null'] },
    detected_plate: { type: ['string', 'null'] },
    matched_session_id: { type: ['string', 'null'] },
    action_taken: {
      type: 'string',
      enum: ['OPENED_AUTO', 'OPENED_ADMIN', 'DENIED_FULL', 'DENIED_MISMATCH'],
    },
    image_url: { type: ['string', 'null'] },
    created_at: { type: 'string' },
  },
} as const;

const DEVICE_STATUS_SCHEMA = {
  type: 'object',
  required: ['device_id', 'is_online'],
  properties: {
    device_id: {
      type: 'string',
      enum: ['esp32-s3', 'stm32h7', 'esp32-cam', 'esp32-p4'],
    },
    is_online: { type: 'boolean' },
    rssi: { type: ['integer', 'null'] },
    uptime_sec: { type: 'integer' },
    last_error: { type: ['string', 'null'] },
    last_seen: { type: 'string' },
  },
} as const;

// ---------------------------------------------------------------------------
// get_parking_status
// ---------------------------------------------------------------------------

const getParkingStatus: ToolDefinition = {
  name: 'get_parking_status',
  description: 'Lay trang thai hien tai cua 10 o do xe va so cho trong con lai',
  inputSchema: { type: 'object', properties: {} },
  outputSchema: {
    type: 'object',
    required: ['free_count', 'total_slots', 'full', 'slots'],
    properties: {
      free_count: { type: 'integer', minimum: 0, maximum: 10 },
      total_slots: { type: 'integer', const: 10 },
      full: { type: 'boolean' },
      slots: { type: 'array', minItems: 10, maxItems: 10, items: SLOT_SCHEMA },
      updated_at: { type: 'string' },
    },
  },
  annotations: { readOnlyHint: true, destructiveHint: false, idempotentHint: true },
  async handler(_args, ctx) {
    const { data, error } = await ctx.client
      .from(T.SLOTS)
      .select('slot_number, row_group, status, is_locked, updated_at')
      .order('slot_number', { ascending: true });

    if (error) throw new Error(`Khong doc duoc parking_slots: ${error.message}`);

    const slots = (data ?? []).map((row) => ({
      slot_number: row.slot_number,
      row_group: row.row_group,
      status: row.status,
      is_locked: row.is_locked,
      updated_at: row.updated_at,
    }));

    const freeCount = slots.filter((s) => s.status === 'FREE' && !s.is_locked).length;
    const latestUpdatedAt = slots.reduce<string | null>((latest, s) => {
      if (!s.updated_at) return latest;
      if (!latest || s.updated_at > latest) return s.updated_at;
      return latest;
    }, null);

    return {
      free_count: freeCount,
      total_slots: 10,
      full: freeCount === 0,
      slots,
      updated_at: latestUpdatedAt ?? new Date().toISOString(),
    };
  },
};

// ---------------------------------------------------------------------------
// get_active_sessions
// ---------------------------------------------------------------------------

const getActiveSessions: ToolDefinition = {
  name: 'get_active_sessions',
  description:
    'Lay danh sach xe dang gui trong bai (RFID, bien so, gio vao, thoi luong da gui)',
  inputSchema: {
    type: 'object',
    properties: {
      limit: { type: 'integer', default: 50, minimum: 1, maximum: 200 },
      plate: {
        type: 'string',
        description: 'Loc theo bien so (khong phan biet hoa thuong, bo dau cach).',
      },
      rfid_suffix: {
        type: 'string',
        minLength: 1,
        maxLength: 16,
        description: 'Loc theo 4 so cuoi cua the RFID.',
      },
    },
  },
  outputSchema: {
    type: 'object',
    required: ['count', 'sessions'],
    properties: {
      count: { type: 'integer', minimum: 0 },
      sessions: { type: 'array', items: SESSION_SCHEMA },
    },
  },
  annotations: { readOnlyHint: true, destructiveHint: false, idempotentHint: true },
  async handler(args, ctx) {
    const limit = clampInt(args['limit'], 1, 200, 50);
    const plate = typeof args['plate'] === 'string' ? normalizePlate(args['plate']) : undefined;
    const rfidSuffix =
      typeof args['rfid_suffix'] === 'string' ? args['rfid_suffix'].toUpperCase() : undefined;

    let builder = ctx.client
      .from(T.SESSIONS)
      .select('*')
      .eq('status', 'ACTIVE')
      .limit(limit);

    if (plate) builder = builder.ilike('plate_in', `%${plate}%`);
    if (rfidSuffix) builder = builder.ilike('rfid_uid', `%${rfidSuffix}%`);

    const { data, error } = await builder;
    if (error) throw new Error(`Khong doc duoc parking_sessions: ${error.message}`);

    const sessions = (data ?? []).map((row) => ({
      id: row.id,
      rfid_uid: row.rfid_uid,
      plate_in: row.plate_in,
      plate_out: row.plate_out,
      plate_verified: row.plate_verified,
      status: row.status,
      time_in: row.time_in,
      time_out: row.time_out,
      fee_amount: row.fee_amount,
      duration_minutes: durationMinutes(row.time_in, new Date().toISOString()),
    }));

    return { count: sessions.length, sessions };
  },
};

// ---------------------------------------------------------------------------
// get_gate_events
// ---------------------------------------------------------------------------

const getGateEvents: ToolDefinition = {
  name: 'get_gate_events',
  description: 'Xem nhat ky su kien ra/vao cong gan nhat',
  inputSchema: {
    type: 'object',
    properties: {
      limit: { type: 'integer', default: 10, minimum: 1, maximum: 50 },
      direction: { type: 'string', enum: ['IN', 'OUT'] },
    },
  },
  outputSchema: {
    type: 'object',
    required: ['count', 'events'],
    properties: {
      count: { type: 'integer', minimum: 0 },
      events: { type: 'array', items: GATE_EVENT_SCHEMA },
    },
  },
  annotations: { readOnlyHint: true, destructiveHint: false, idempotentHint: true },
  async handler(args, ctx) {
    const limit = clampInt(args['limit'], 1, 50, 10);
    const direction = args['direction'];

    let builder = ctx.client
      .from(T.EVENTS)
      .select('*')
      .order('created_at', { ascending: false })
      .limit(limit);

    if (direction === 'IN' || direction === 'OUT') {
      builder = builder.eq('direction', direction);
    }

    const { data, error } = await builder;
    if (error) throw new Error(`Khong doc duoc gate_events: ${error.message}`);

    const events = (data ?? []).map((row) => ({
      id: Number(row.id),
      direction: row.direction,
      rfid_uid: row.rfid_uid,
      detected_plate: row.detected_plate,
      matched_session_id: row.matched_session_id,
      action_taken: row.action_taken,
      image_url: row.image_url,
      created_at: row.created_at,
    }));

    return { count: events.length, events };
  },
};

// ---------------------------------------------------------------------------
// get_device_health
// ---------------------------------------------------------------------------

const getDeviceHealth: ToolDefinition = {
  name: 'get_device_health',
  description:
    'Kiem tra trang thai Online/Offline cua 4 MCU (esp32-s3, stm32h7, esp32-cam, esp32-p4)',
  inputSchema: { type: 'object', properties: {} },
  outputSchema: {
    type: 'object',
    required: ['count', 'devices', 'all_online'],
    properties: {
      count: { type: 'integer', minimum: 0, maximum: 4 },
      all_online: { type: 'boolean' },
      devices: { type: 'array', items: DEVICE_STATUS_SCHEMA },
    },
  },
  annotations: { readOnlyHint: true, destructiveHint: false, idempotentHint: true },
  async handler(_args, ctx) {
    const { data, error } = await ctx.client
      .from(T.DEVICES)
      .select('*')
      .order('device_id', { ascending: true });
    if (error) throw new Error(`Khong doc duoc device_status: ${error.message}`);

    const devices = (data ?? []).map((row) => ({
      device_id: row.device_id,
      is_online: row.is_online,
      rssi: row.rssi,
      uptime_sec: row.uptime_sec,
      last_error: row.last_error,
      last_seen: row.last_seen,
    }));

    return {
      count: devices.length,
      all_online: devices.length > 0 && devices.every((d) => d.is_online),
      devices,
    };
  },
};

// ---------------------------------------------------------------------------
// control_gate_servo
// ---------------------------------------------------------------------------

const controlGateServo: ToolDefinition = {
  name: 'control_gate_servo',
  description: 'Gui lenh mo hoac dong thanh chan Servo tu xa (chi dung cho Admin)',
  inputSchema: {
    type: 'object',
    required: ['action'],
    properties: {
      action: { type: 'string', enum: ['OPEN_SERVO', 'CLOSE_SERVO', 'OVERRIDE_ALLOW'] },
      session_id: {
        type: 'string',
        format: 'uuid',
        description: 'Phien can xac nhan - bat buoc voi OVERRIDE_ALLOW.',
      },
      issued_by: { type: 'string', maxLength: 128, description: 'Dinh danh nguoi/agent phat hanh lenh.' },
    },
  },
  outputSchema: {
    type: 'object',
    required: ['command_id', 'action', 'accepted'],
    properties: {
      command_id: { type: 'string' },
      action: { type: 'string', enum: ['OPEN_SERVO', 'CLOSE_SERVO', 'OVERRIDE_ALLOW'] },
      accepted: { type: 'boolean' },
      reason: { type: ['string', 'null'], description: 'Ly do tu choi lenh (vd: thieu session_id, thieu quyen Admin).' },
      published_at: { type: 'string' },
    },
  },
  annotations: { readOnlyHint: false, destructiveHint: true, idempotentHint: false },
  async handler(args, ctx) {
    const action = args['action'];
    const sessionId = typeof args['session_id'] === 'string' ? args['session_id'] : null;
    const issuedBy =
      typeof args['issued_by'] === 'string' ? args['issued_by'].slice(0, 128) : undefined;

    const commandId = uuid();
    const publishedAt = new Date().toISOString();

    const reject = (reason: string) => ({
      command_id: commandId,
      action: action as 'OPEN_SERVO',
      accepted: false,
      reason,
      published_at: publishedAt,
    });

    if (action !== 'OPEN_SERVO' && action !== 'CLOSE_SERVO' && action !== 'OVERRIDE_ALLOW') {
      return reject('Action khong hop le.');
    }

    // OVERRIDE_ALLOW phai kem session_id.
    if (action === 'OVERRIDE_ALLOW' && !sessionId) {
      return reject('OVERRIDE_ALLOW bat buoc co session_id.');
    }

    // Kiem tra quyen Admin. Neu khong cau hinh token -> cho qua (dev mode).
    if (ctx.adminToken) {
      if (!ctx.callerToken || ctx.callerToken !== ctx.adminToken) {
        return reject('Khong co quyen Admin de dieu khien cong.');
      }
    }

    try {
      await ctx.publisher.publish({
        command_id: commandId,
        action,
        session_id: sessionId,
        issued_by: issuedBy,
        ts: Math.floor(Date.now() / 1000),
      });
    } catch (err) {
      const message = err instanceof Error ? err.message : String(err);
      return reject(`Khong gui duoc lenh xuong firmware: ${message}`);
    }

    return {
      command_id: commandId,
      action,
      accepted: true,
      reason: null,
      published_at: publishedAt,
    };
  },
};

// ---------------------------------------------------------------------------

export const TOOLS: ToolDefinition[] = [
  getParkingStatus,
  getActiveSessions,
  getGateEvents,
  getDeviceHealth,
  controlGateServo,
];

export function getTool(name: string): ToolDefinition | undefined {
  return TOOLS.find((t) => t.name === name);
}

/** Danh sach tool theo shape MCP `tools/list`. */
export function listToolsPayload() {
  return {
    tools: TOOLS.map((t) => ({
      name: t.name,
      description: t.description,
      inputSchema: t.inputSchema,
      outputSchema: t.outputSchema,
      annotations: t.annotations,
    })),
  };
}

function clampInt(value: unknown, min: number, max: number, fallback: number): number {
  const n = typeof value === 'number' ? value : Number(value);
  if (!Number.isFinite(n)) return fallback;
  return Math.min(max, Math.max(min, Math.trunc(n)));
}
