/**
 * Data layer cho `apps/web-user`.
 *
 * Toan bo truy van duoc boc qua `@spot-telemetry/supabase-client` de moi app
 * dung chung mot cau hinh va mot bo kiem tra kieu du lieu. App khong dung
 * `SUPABASE_SERVICE_ROLE_KEY` — chi dung anon key.
 */

import {
  createBrowserClient,
  fetchParkingOverview,
  findActiveSessions,
  fetchGateEvents,
  type ParkingOverview,
  type SpotTelemetryClient,
} from '@spot-telemetry/supabase-client';
import { calculateFee } from '@spot-telemetry/parking-utils';
import type { ParkingSession, GateEvent } from '@spot-telemetry/shared-types';

let cachedClient: SpotTelemetryClient | null = null;

/**
 * Doc bien moi truong theo co hai "khong gian":
 * - Vite (web): chi expose `import.meta.env.VITE_*`.
 * - Node/SSR: doc `process.env`.
 *
 * `import.meta.env` khong ton tai o Node — can bao ve bang `typeof`.
 */
function readEnv(...names: string[]): string | undefined {
  const viteEnv = (import.meta as unknown as { env?: Record<string, string | undefined> }).env;
  for (const name of names) {
    const fromVite = viteEnv?.[name];
    if (fromVite && fromVite.trim() && !fromVite.startsWith('your-')) return fromVite.trim();
  }
  for (const name of names) {
    const fromNode = typeof process !== 'undefined' ? process.env?.[name] : undefined;
    if (fromNode && fromNode.trim() && !fromNode.startsWith('your-')) return fromNode.trim();
  }
  return undefined;
}

/**
 * Client Supabase cho browser. Tien ich nen tao mot lan duy nhat.
 *
 * @throws khi thieu `VITE_SUPABASE_URL` / `VITE_SUPABASE_ANON_KEY` — xem `.env.example`.
 */
export function getBrowserClient(): SpotTelemetryClient {
  if (!cachedClient) {
    cachedClient = createBrowserClient({
      url: readEnv('VITE_SUPABASE_URL', 'SUPABASE_URL', 'NEXT_PUBLIC_SUPABASE_URL'),
      key: readEnv(
        'VITE_SUPABASE_ANON_KEY',
        'SUPABASE_ANON_KEY',
        'NEXT_PUBLIC_SUPABASE_ANON_KEY'
      ),
    });
  }
  return cachedClient;
}

export type { ParkingOverview, ParkingSession, GateEvent };

export interface UserDashboardData {
  overview: ParkingOverview | null;
  sessions: ParkingSession[];
  events: GateEvent[];
}

/** Tai mot lan du lieu tong hop cho trang chu. */
export async function loadUserDashboard(): Promise<UserDashboardData> {
  const client = getBrowserClient();
  const [overview, sessions, events] = await Promise.all([
    fetchParkingOverview(client),
    findActiveSessions(client, { limit: 50 }),
    fetchGateEvents(client, { limit: 10 }),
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
 * Chuan hoa dau vao bang `normalizePlate` cua `@spot-telemetry/parking-utils`.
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

  const sessions = await findActiveSessions(getBrowserClient(), {
    plate: plate || undefined,
    rfidSuffix: rfidSuffix || undefined,
    limit: 20,
  });
  return { sessions, error: null };
}

/** Doi phong moi theo giay. */
export function formatDuration(timeIn: string, now: Date = new Date()): string {
  const start = new Date(timeIn).getTime();
  if (Number.isNaN(start)) return '—';
  const minutes = Math.max(0, Math.floor((now.getTime() - start) / 60_000));
  const hours = Math.floor(minutes / 60);
  const rest = minutes % 60;
  if (hours === 0) return `${rest} phut`;
  return `${hours} gio ${rest} phut`;
}

/** Phi gia tien theo moc tinh tien cua `@spot-telemetry/parking-utils`. */
export function formatFee(feeAmount: number): string {
  return `${feeAmount.toLocaleString('vi-VN')} VND`;
}

/** Moc phi theo gio — dung chung quy tac voi backend. */
export function estimateFee(timeIn: string, now: Date = new Date()): number {
  return calculateFee(timeIn, now);
}
