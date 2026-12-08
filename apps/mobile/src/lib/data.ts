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
 * - Expo: chi expose `EXPO_PUBLIC_*` qua `process.env` (Metro inline them).
 * - Neu chay trong Node (test), doc `process.env` binh thuong.
 *
 * KHONG dung `import.meta.env` o day — Metro khong cung cap.
 */
function readEnv(...names: string[]): string | undefined {
  for (const name of names) {
    const value = typeof process !== 'undefined' ? process.env?.[name] : undefined;
    if (value && value.trim() && !value.startsWith('your-')) return value.trim();
  }
  return undefined;
}

export function getClient(): SpotTelemetryClient {
  if (!cachedClient) {
    cachedClient = createBrowserClient({
      url: readEnv('EXPO_PUBLIC_SUPABASE_URL', 'SUPABASE_URL'),
      key: readEnv('EXPO_PUBLIC_SUPABASE_ANON_KEY', 'SUPABASE_ANON_KEY'),
    });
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
