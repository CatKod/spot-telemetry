/**
 * Shared Supabase client factory & table constants.
 *
 * Dung chung cho ca `apps/*` (client-side, anon key) va `services/*` (server-side,
 * service role key). KHONG bao gio hardcode secret — lay tu bien moi truong.
 */

import { createClient, type SupabaseClient } from '@supabase/supabase-js';
import type { Database } from '../../../contracts/database/types.ts';

export const TABLES = {
  PARKING_SLOTS: 'parking_slots',
  RFID_CARDS: 'rfid_cards',
  PARKING_SESSIONS: 'parking_sessions',
  GATE_EVENTS: 'gate_events',
  DEVICE_STATUS: 'device_status',
} as const;

export const STORAGE_BUCKET = 'plate-images';

export type SpotTelemetryClient = SupabaseClient<Database>;

export interface CreateClientOptions {
  /** URL cua Supabase project. Mac dinh doc tu `SUPABASE_URL` / `NEXT_PUBLIC_SUPABASE_URL` / `EXPO_PUBLIC_SUPABASE_URL`. */
  url?: string;
  /** Anon key hoac service role key. Mac dinh doc tu `SUPABASE_ANON_KEY` / `NEXT_PUBLIC_SUPABASE_ANON_KEY` / `SUPABASE_SERVICE_ROLE_KEY`. */
  key?: string;
  /**
   * `false` cho server-side worker (mqtt-bridge) — khong luu session, khong refresh token.
   * Bat buoc cho worker: neu mot client khoi dong bang service key van mang user JWT,
   * PostgREST se chuyen sang `authenticated` va ap dung RLS cua user do.
   */
  persistSession?: boolean;
  autoRefreshToken?: boolean;
  detectSessionInUrl?: boolean;
}

function cleanEnv(value: string | undefined): string | undefined {
  if (value && value.trim() && !value.startsWith('your-')) return value.trim();
  return undefined;
}

function pickEnv(...names: string[]): string | undefined {
  for (const name of names) {
    // `process` khong ton tai trong trinh duyet (bundle cua Vite) — phai bao ve.
    const value = typeof process !== 'undefined' ? process.env?.[name] : undefined;
    const cleaned = cleanEnv(value);
    if (cleaned) return cleaned;
  }
  return undefined;
}

export class SupabaseConfigError extends Error {
  constructor(message: string) {
    super(message);
    this.name = 'SupabaseConfigError';
  }
}

/**
 * Tao Supabase client da generic theo `Database` (sinh tu `contracts/database/types.ts`).
 *
 * @throws {SupabaseConfigError} khi thieu URL hoac key.
 */
export function createSpotTelemetryClient(options: CreateClientOptions = {}): SpotTelemetryClient {
  // Static dot-access bat buoc cho Next.js / Expo client bundle inlining
  const staticUrl =
    typeof process !== 'undefined'
      ? cleanEnv(process.env.NEXT_PUBLIC_SUPABASE_URL) ??
        cleanEnv(process.env.EXPO_PUBLIC_SUPABASE_URL)
      : undefined;
  const staticKey =
    typeof process !== 'undefined'
      ? cleanEnv(process.env.NEXT_PUBLIC_SUPABASE_ANON_KEY) ??
        cleanEnv(process.env.EXPO_PUBLIC_SUPABASE_ANON_KEY)
      : undefined;

  const url =
    options.url ??
    staticUrl ??
    pickEnv(
      'SUPABASE_URL',
      'VITE_SUPABASE_URL',
      'NEXT_PUBLIC_SUPABASE_URL',
      'EXPO_PUBLIC_SUPABASE_URL'
    );
  const key =
    options.key ??
    staticKey ??
    pickEnv(
      'SUPABASE_ANON_KEY',
      'VITE_SUPABASE_ANON_KEY',
      'NEXT_PUBLIC_SUPABASE_ANON_KEY',
      'EXPO_PUBLIC_SUPABASE_ANON_KEY',
      'SUPABASE_SERVICE_ROLE_KEY'
    );

  if (!url) {
    throw new SupabaseConfigError(
      'Thieu SUPABASE_URL (hoac NEXT_PUBLIC_SUPABASE_URL / EXPO_PUBLIC_SUPABASE_URL).'
    );
  }
  if (!key) {
    throw new SupabaseConfigError(
      'Thieu SUPABASE_ANON_KEY (hoac SUPABASE_SERVICE_ROLE_KEY / bien PUBLIC tuong ung).'
    );
  }

  const persistSession = options.persistSession ?? false;

  return createClient<Database>(url, key, {
    auth: {
      persistSession,
      autoRefreshToken: options.autoRefreshToken ?? persistSession,
      detectSessionInUrl: options.detectSessionInUrl ?? persistSession,
    },
  });
}

/**
 * Client server-side cho worker: khong session, khong refresh — RLS duoc bo qua vi service_role.
 * Cho phep truyen `url`/`key` de test hoac khi worker can config rieng.
 */
export function createServerClient(options: CreateClientOptions = {}): SpotTelemetryClient {
  return createSpotTelemetryClient({
    url: options.url ?? pickEnv('SUPABASE_URL', 'NEXT_PUBLIC_SUPABASE_URL', 'VITE_SUPABASE_URL'),
    key: options.key ?? pickEnv('SUPABASE_SERVICE_ROLE_KEY', 'SUPABASE_ANON_KEY'),
    persistSession: false,
    autoRefreshToken: false,
    detectSessionInUrl: false,
    ...options,
  });
}

/**
 * Client client-side cho web/mobile: giu session de dang nhap hoat dong.
 *
 * Cho phep truyen `url`/`key` — can thiet khi env doc tu khong phai `process.env`
 * (vi du Vite: `import.meta.env.VITE_*`).
 */
export function createBrowserClient(options: CreateClientOptions = {}): SpotTelemetryClient {
  return createSpotTelemetryClient({
    persistSession: true,
    autoRefreshToken: true,
    detectSessionInUrl: true,
    ...options,
  });
}

// ---------------------------------------------------------------------------
// Query helpers — gom logic truy van lai, dung chung cho ca web va mobile.
// ---------------------------------------------------------------------------

/** Trang thai 10 o do, kem so o trong. */
export interface ParkingOverview {
  freeCount: number;
  totalSlots: number;
  full: boolean;
  slots: Array<{
    slot_number: number;
    row_group: 1 | 2;
    status: Database['public']['Enums']['slot_status'];
    is_locked: boolean;
    updated_at: string;
  }>;
}

/**
 * Tai trang thai 10 o do. Tra `null` khi query that bai (khong nem loi) de
 * caller tu quyet dinh fallback.
 */
export async function fetchParkingOverview(
  client: SpotTelemetryClient
): Promise<ParkingOverview | null> {
  const { data, error } = await client
    .from(TABLES.PARKING_SLOTS)
    .select('slot_number, row_group, status, is_locked, updated_at')
    .order('slot_number', { ascending: true });

  if (error || !data) return null;

  const slots = data.map((row) => ({
    slot_number: row.slot_number,
    row_group: (row.row_group === 2 ? 2 : 1) as 1 | 2,
    status: row.status,
    is_locked: row.is_locked,
    updated_at: row.updated_at,
  }));

  const freeCount = slots.filter((s) => s.status === 'FREE').length;

  return {
    freeCount,
    totalSlots: slots.length,
    full: freeCount === 0,
    slots,
  };
}

/**
 * Tra cuu phien dang gui theo bien so hoac 4 so cuoi the RFID.
 * Chuoi rong -> tra danh sach tat ca phien dang gui.
 */
export async function findActiveSessions(
  client: SpotTelemetryClient,
  query: { plate?: string; rfidSuffix?: string; limit?: number } = {}
): Promise<Database['public']['Tables']['parking_sessions']['Row'][]> {
  const limit = query.limit ?? 50;
  let builder = client
    .from(TABLES.PARKING_SESSIONS)
    .select('*')
    .eq('status', 'ACTIVE')
    .limit(limit);

  if (query.plate) {
    builder = builder.ilike('plate_in', `%${query.plate.toUpperCase()}%`);
  }
  if (query.rfidSuffix) {
    builder = builder.ilike('rfid_uid', `%${query.rfidSuffix.toUpperCase()}%`);
  }

  const { data, error } = await builder;
  if (error || !data) return [];
  return data;
}

/** Danh sach su kien cong gan nhat. */
export async function fetchGateEvents(
  client: SpotTelemetryClient,
  options: { limit?: number; direction?: 'IN' | 'OUT' } = {}
): Promise<Database['public']['Tables']['gate_events']['Row'][]> {
  const limit = options.limit ?? 10;
  let builder = client
    .from(TABLES.GATE_EVENTS)
    .select('*')
    .order('created_at', { ascending: false })
    .limit(limit);

  if (options.direction) {
    builder = builder.eq('direction', options.direction);
  }

  const { data, error } = await builder;
  if (error || !data) return [];
  return data;
}

/** Trang thai suc khoe 4 MCU. */
export async function fetchDeviceHealth(
  client: SpotTelemetryClient
): Promise<Database['public']['Tables']['device_status']['Row'][]> {
  const { data, error } = await client
    .from(TABLES.DEVICE_STATUS)
    .select('*')
    .order('device_id', { ascending: true });
  if (error || !data) return [];
  return data;
}

/** URL cong khai cua anh bien so trong Storage bucket `plate-images`. */
export function plateImagePublicUrl(
  client: SpotTelemetryClient,
  path: string
): string | null {
  const { data } = client.storage.from(STORAGE_BUCKET).getPublicUrl(path);
  return data.publicUrl ?? null;
}
