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
