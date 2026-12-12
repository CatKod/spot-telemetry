/**
 * Data layer cho `apps/mobile` (Expo / React Native).
 *
 * Client-side: chi dung anon key. Bien moi truong Expo phai co tien to
 * `EXPO_PUBLIC_` de duoc inline vao bundle (xem `.env.example`).
 */

import {
  createBrowserClient,
  fetchParkingOverview,
  fetchGateEvents,
  findActiveSessions,
  type ParkingOverview,
  type SpotTelemetryClient,
} from '@spot-telemetry/supabase-client';
import { calculateFee, durationMinutes } from '@spot-telemetry/parking-utils';
import type { GateEvent, ParkingSession } from '@spot-telemetry/shared-types';

let cachedClient: SpotTelemetryClient | null = null;

/**
 * Doc bien moi truong:
 * - Expo / Metro chi inline `process.env.EXPO_PUBLIC_*` khi truy cap tinh
 *   (dot-property); khong dung `process.env[name]` dong vi Babel se bo qua.
 * - Fallback `SUPABASE_URL` / `SUPABASE_ANON_KEY` giu cho Node test.
 */
function cleanEnv(value: string | undefined): string | undefined {
  const trimmed = value?.trim();
  if (!trimmed || trimmed.startsWith('your-')) return undefined;
  return trimmed;
}

export function getClient(): SpotTelemetryClient {
  if (!cachedClient) {
    const url =
      cleanEnv(process.env.EXPO_PUBLIC_SUPABASE_URL) ??
      cleanEnv(typeof process !== 'undefined' ? process.env?.SUPABASE_URL : undefined);
    const key =
      cleanEnv(process.env.EXPO_PUBLIC_SUPABASE_ANON_KEY) ??
      cleanEnv(typeof process !== 'undefined' ? process.env?.SUPABASE_ANON_KEY : undefined);

    cachedClient = createBrowserClient({ url, key });
  }
  return cachedClient;
}

export type { ParkingOverview, ParkingSession, GateEvent };

export interface MobileDashboardData {
  overview: ParkingOverview | null;
  sessions: ParkingSession[];
  events: GateEvent[];
}

export async function loadMobileDashboard(): Promise<MobileDashboardData> {
  const client = getClient();
  const [overview, sessions, events] = await Promise.all([
    fetchParkingOverview(client),
    findActiveSessions(client, { limit: 50 }),
    fetchGateEvents(client, { limit: 20 }),
  ]);
  return { overview, sessions, events };
}

export interface LookupResult {
  sessions: ParkingSession[];
  /** Chuoi thong bao loi de hien thi cho nguoi dung. */
  error: string | null;
}

/**
 * Tra cuu phien dang gui theo bien so hoac 4 so cuoi the RFID.
 * Dung chung quy tac kiem tra dau vao voi `apps/web-user`.
 */
export async function lookupActiveSession(input: {
  plate?: string;
  rfidSuffix?: string;
}): Promise<LookupResult> {
  const plate = input.plate?.trim().toUpperCase() ?? '';
  const rfidSuffix = input.rfidSuffix?.trim().toUpperCase() ?? '';

  if (!plate && !rfidSuffix) {
    return { sessions: [], error: 'Nhap bien so hoac 4 so cuoi the RFID.' };
  }
  if (plate.length > 16) {
    return { sessions: [], error: 'Bien so qua dai (toi da 16 ky tu).' };
  }
  if (rfidSuffix && !/^[0-9A-F]{4}$/.test(rfidSuffix)) {
    return { sessions: [], error: '4 so cuoi the RFID phai la 4 ky tu hex (0-9, A-F).' };
  }

  const sessions = await findActiveSessions(getClient(), {
    plate: plate || undefined,
    rfidSuffix: rfidSuffix || undefined,
    limit: 20,
  });
  return { sessions, error: null };
}

/** Thoi luong gui (phut) cua phien. */
export function sessionDurationMinutes(session: ParkingSession, now: Date = new Date()): number {
  return durationMinutes(session.time_in, now);
}

/** Phi du kien theo moc phi tinh tien. */
export function sessionEstimatedFee(session: ParkingSession, now: Date = new Date()): number {
  return calculateFee(session.time_in, now);
}

/** Chia 10 o thanh 2 hang x 5 o theo `row_group`. */
export function splitSlotsByRow(
  slots: ParkingOverview['slots']
): { row1: ParkingOverview['slots']; row2: ParkingOverview['slots'] } {
  return {
    row1: slots.filter((s) => s.row_group === 1).sort((a, b) => a.slot_number - b.slot_number),
    row2: slots.filter((s) => s.row_group === 2).sort((a, b) => a.slot_number - b.slot_number),
  };
}

/** Nhan tieng Viet cho trang thai o do. */
export function slotStatusLabel(status: ParkingOverview['slots'][number]['status']): string {
  switch (status) {
    case 'FREE':
      return 'Trống';
    case 'OCCUPIED':
      return 'Có xe';
    case 'MAINTENANCE':
      return 'Bảo trì';
    default:
      return status;
  }
}
