export type SlotStatus = 'FREE' | 'OCCUPIED' | 'MAINTENANCE';
export type SessionStatus = 'ACTIVE' | 'COMPLETED' | 'ALERT_MISMATCH' | 'CANCELLED';
export type GateDirection = 'IN' | 'OUT';
export type DeviceNodeId = 'esp32-s3' | 'stm32h7' | 'esp32-cam' | 'esp32-p4';

export type GateActionTaken =
  | 'OPENED_AUTO'
  | 'OPENED_ADMIN'
  | 'DENIED_FULL'
  | 'DENIED_MISMATCH';

export interface ParkingSlot {
  slot_number: number;
  row_group: 1 | 2;
  status: SlotStatus;
  is_locked: boolean;
  updated_at: string;
}

export interface RfidCard {
  uid: string;
  label: string | null;
  default_plate: string | null;
  is_master: boolean;
  is_active: boolean;
  created_at: string;
}

export interface ParkingSession {
  id: string;
  rfid_uid: string;
  plate_in: string | null;
  plate_out: string | null;
  plate_verified: boolean;
  plate_image_in_url: string | null;
  plate_image_out_url: string | null;
  status: SessionStatus;
  time_in: string;
  time_out: string | null;
  fee_amount: number;
  admin_note: string | null;
}

export interface GateEvent {
  id: number;
  direction: GateDirection;
  rfid_uid: string | null;
  detected_plate: string | null;
  matched_session_id: string | null;
  action_taken: GateActionTaken;
  image_url: string | null;
  created_at: string;
}

export interface DeviceStatus {
  device_id: DeviceNodeId;
  is_online: boolean;
  rssi: number | null;
  uptime_sec: number;
  last_error: string | null;
  last_seen: string;
}

// ---------------------------------------------------------------------------
// Wire types — giong JSON Schema trong contracts/mqtt-topics/ va
// contracts/uart-protocol/. Ke dung cho TS phia server/app (web, mobile,
// mqtt-bridge, mqtt-simulator). Firmware C khong dung cac type nay.
// ---------------------------------------------------------------------------

/** Payload topic `{prefix}/slots/state` — xem contracts/mqtt-topics/slots.schema.json */
export interface SlotsStatePayload {
  ts: number;
  free_count: number;
  full?: boolean;
  slots: Array<{ slot: number; occupied: boolean; locked?: boolean }>;
}

/** Payload topic `{prefix}/gate/event` — xem contracts/mqtt-topics/gate-event.schema.json */
export interface GateEventPayload {
  ts: number;
  direction: GateDirection;
  /** Chuoi rong "" khi khong doc duoc the; xem schema. */
  rfid_uid: string;
  plate: string | null;
  plate_confidence: number | null;
  action_taken: GateActionTaken;
  image_url?: string | null;
  session_id?: string | null;
}

/** Payload topic `{prefix}/gate/command` — xem contracts/mqtt-topics/gate-command.schema.json */
export interface GateCommandPayload {
  command_id: string;
  action: 'OPEN_SERVO' | 'CLOSE_SERVO' | 'OVERRIDE_ALLOW';
  session_id?: string | null;
  issued_by?: string;
  ts?: number;
}

/** Payload topic `{prefix}/devices/heartbeat` — xem contracts/mqtt-topics/heartbeat.schema.json */
export interface DeviceHeartbeatPayload {
  ts: number;
  gateway_rssi: number;
  nodes: Record<
    DeviceNodeId,
    { online: boolean; uptime_sec?: number; last_error?: string | null }
  >;
}

// --- UART NDJSON frames ---

export type H7ToS3Message =
  | { type: 'slots'; mask: string; free: number }
  | { type: 'gate_trigger'; present: boolean; distance_cm?: number }
  | { type: 'rfid'; uid: string; dir: GateDirection }
  | { type: 'heartbeat'; uptime_sec?: number; err?: string | null };

export type S3ToH7Message =
  | {
      type: 'cmd';
      servo: 'OPEN' | 'CLOSE' | 'HOLD';
      tft_msg?: string;
      tft_color?: 'GREEN' | 'RED' | 'YELLOW' | 'BLUE' | 'WHITE';
      hold_ms?: number;
      cmd_id?: string;
    }
  | { type: 'heartbeat_ack'; uptime_sec?: number };

export type S3CamMessage =
  | { type: 'capture'; req_id: string; flash?: boolean }
  | { type: 'ocr_result'; req_id: string; plate: string; conf?: number; image_b64?: string }
  | { type: 'ocr_error'; req_id: string; error: string; timeout?: boolean };

export type S3P4Message =
  | {
      type: 'ctx';
      free: number;
      occupied: number[];
      gate: 'OPEN' | 'CLOSED';
      ts?: number;
      recent_in?: Array<{ plate: string; time_in: string }>;
    }
  | { type: 'tool_req'; tool: 'GET_SLOTS' | 'CHECK_CARD' | 'GET_SESSION'; arg?: string | null; req_id?: string }
  | { type: 'tool_res'; req_id: string; ok: boolean; data?: Record<string, unknown> | null };
