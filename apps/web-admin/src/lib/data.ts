/**
 * Data layer cho `apps/web-admin`.
 *
 * Ghi chu: Web Admin doc/ghi qua Supabase bang **anon key** + RLS cua
 * `contracts/database/0002_rls_grants.sql`. Cac thao tac pha hu (mo cong,
 * sua bien so mo) yeu cau session dang nhap co role `admin`.
 */

import {
  createBrowserClient,
  fetchParkingOverview,
  fetchGateEvents,
  fetchDeviceHealth,
  plateImagePublicUrl,
  type ParkingOverview,
  type SpotTelemetryClient,
} from '@spot-telemetry/supabase-client';
import type {
  GateEvent,
  DeviceStatus,
  ParkingSession,
  SlotStatus,
} from '@spot-telemetry/shared-types';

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

export type { ParkingOverview, GateEvent, DeviceStatus, ParkingSession, SlotStatus };

export interface AdminDashboardData {
  overview: ParkingOverview | null;
  events: GateEvent[];
  devices: DeviceStatus[];
}

/** Tai mot lan du lieu tong hop cho trang quan tri. */
export async function loadAdminDashboard(): Promise<AdminDashboardData> {
  const client = getBrowserClient();
  const [overview, events, devices] = await Promise.all([
    fetchParkingOverview(client),
    fetchGateEvents(client, { limit: 200 }),
    fetchDeviceHealth(client),
  ]);
  return { overview, events, devices };
}

/** Cac su kien cong co hanh dong `DENIED_MISMATCH` — hang doi fallback can Admin xu ly. */
export function pickFallbackQueue(events: GateEvent[]): GateEvent[] {
  return events.filter((e) => e.action_taken === 'DENIED_MISMATCH');
}

/** URL cong khai cua anh bien so (Storage bucket `plate-images`). */
export function resolvePlateImageUrl(pathOrUrl: string | null): string | null {
  if (!pathOrUrl) return null;
  if (pathOrUrl.startsWith('http://') || pathOrUrl.startsWith('https://')) return pathOrUrl;
  return plateImagePublicUrl(getBrowserClient(), pathOrUrl);
}

/** Khóa / bảo trì một ô đỗ. */
export async function setSlotMaintenance(
  slotNumber: number,
  locked: boolean
): Promise<{ ok: boolean; error: string | null }> {
  const { error } = await getBrowserClient()
    .from('parking_slots')
    .update({ is_locked: locked })
    .eq('slot_number', slotNumber);
  if (error) return { ok: false, error: error.message };
  return { ok: true, error: null };
}

/** Sửa biển số mờ của một phiên đang gửi (fallback OCR / admin nhập tay). */
export async function correctSessionPlate(
  sessionId: string,
  plate: string,
  adminNote?: string
): Promise<{ ok: boolean; error: string | null }> {
  const { error } = await getBrowserClient()
    .from('parking_sessions')
    .update({ plate_in: plate.toUpperCase(), plate_verified: true, admin_note: adminNote ?? null })
    .eq('id', sessionId);
  if (error) return { ok: false, error: error.message };
  return { ok: true, error: null };
}

/** Ghi chu cho quan tri vien vao mot su kien cong. */
export async function annotateSession(
  sessionId: string,
  note: string
): Promise<{ ok: boolean; error: string | null }> {
  const { error } = await getBrowserClient()
    .from('parking_sessions')
    .update({ admin_note: note })
    .eq('id', sessionId);
  if (error) return { ok: false, error: error.message };
  return { ok: true, error: null };
}

/** Lay danh sach the RFID da dang ky. */
export async function listRfidCards(): Promise<
  Array<{ uid: string; label: string | null; default_plate: string | null; is_master: boolean; is_active: boolean }>
> {
  const { data, error } = await getBrowserClient()
    .from('rfid_cards')
    .select('uid, label, default_plate, is_master, is_active')
    .order('uid', { ascending: true });
  if (error) {
    throw new Error(error.message);
  }
  return data ?? [];
}

/**
 * Gui lenh mo / dong thanh chan.
 *
 * `transport` la abstraction: app web thuong goi MCP Worker qua HTTP
 * (`/mcp` cua `services/mcp-worker`), nhung don gian hon la goi truc tiep
 * MQTT `gate/command` qua mot API route. Interface nay giu cho UI khong phu
 * thuoc vao phuong thuc truy van.
 */
export interface GateCommandTransport {
  send: (command: {
    action: 'OPEN_SERVO' | 'CLOSE_SERVO' | 'OVERRIDE_ALLOW';
    session_id?: string | null;
    issued_by?: string;
  }) => Promise<{ accepted: boolean; reason: string | null }>;
}

/**
 * Transport mac dinh: goi route `/api/gate-command` cua chinh app nay.
 *
 * Route duoc phuc vu boi:
 * - Cloudflare Pages Function: `functions/api/gate-command.ts`
 * - Vite dev middleware: `vite.config.ts`
 *
 * Route nay chay server-side nen `ADMIN_TOKEN` khong bao gio lo ra trinh
 * duyet. `OVERRIDE_ALLOW` se duoc Worker kiem tra lai quyen truoc khi publish.
 */
export function createHttpGateCommandTransport(
  endpoint = '/api/gate-command'
): GateCommandTransport {
  return {
    async send(command) {
      let res: Response;
      try {
        res = await fetch(endpoint, {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify(command),
        });
      } catch (error) {
        const detail = error instanceof Error ? error.message : 'lỗi mạng';
        return {
          accepted: false,
          reason: `Không kết nối được máy chủ điều khiển: ${detail}`,
        };
      }

      const body = (await res.json().catch(() => null)) as {
        accepted?: boolean;
        reason?: string | null;
      } | null;

      if (!res.ok) {
        return {
          accepted: false,
          reason:
            body?.reason ??
            `Máy chủ điều khiển trả về lỗi ${res.status}${
              res.status === 502 ? ' (không gửi được lệnh xuống firmware)' : ''
            }.`,
        };
      }

      return { accepted: body?.accepted === true, reason: body?.reason ?? null };
    },
  };
}

/** Doi trang thai online/offline thanh mot nhan de hien thi. */
export function deviceLabel(deviceId: string): string {
  switch (deviceId) {
    case 'esp32-s3':
      return 'ESP32-S3 (Gateway)';
    case 'stm32h7':
      return 'STM32H7 (I/O trung tâm)';
    case 'esp32-cam':
      return 'ESP32-CAM (OCR biển số)';
    case 'esp32-p4':
      return 'ESP32-P4 (Chatbot)';
    default:
      return deviceId;
  }
}
