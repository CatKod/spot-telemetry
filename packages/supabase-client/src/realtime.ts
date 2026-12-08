/**
 * Realtime subscription helpers — dung chung cho web va mobile.
 *
 * Contract `contracts/database/0002_rls_grants.sql` §7 da them 5 bang vao
 * publication `supabase_realtime`. Bai nay boc phan subscribe phu thuoc vao
 * client de app khong phai tu viet lai `channel().on(...).subscribe()`.
 *
 * **Luong su dung trong app:**
 * 1. Poll (fallback) — luon chay, dam bao du lieu du khi realtime that bai.
 * 2. Realtime — subscribe, khi co event thi trigger lai fetch.
 *
 * Hai kenhong thay the nhau: poll la fallback, realtime la duong nhanh.
 */

import type { RealtimeChannel, SupabaseClient } from '@supabase/supabase-js';
import { TABLES } from './index.ts';

export interface SubscriptionOptions {
  /** Ten channel. Mac dinh `spot-<table>`. */
  channelName?: string;
  /** Loc theo cot cu the, vi du `{ status: 'ACTIVE' }`. */
  filter?: Record<string, string | number | boolean>;
  /** Callback khi co thay doi (INSERT/UPDATE/DELETE). */
  onChange: () => void;
  /** Callback khi trang thai channel thay doi. */
  onStatus?: (status: string) => void;
  /** Khoang cach polling fallback (ms). `0` = tat polling. Mac dinh 10_000. */
  pollIntervalMs?: number;
  /** Ham tai du lieu cho polling fallback. */
  poll?: () => Promise<unknown>;
}

/**
 * Tao mot channel realtime theo doi bang.
 *
 * @returns Ham unsubscribe. No cung tat polling fallback.
 */
export function subscribeToTable(
  client: SupabaseClient,
  table: string,
  options: SubscriptionOptions
): () => void {
  const channelName = options.channelName ?? `spot-${table}`;
  const pollIntervalMs = options.pollIntervalMs ?? 10_000;

  let channel: RealtimeChannel | null = null;

  channel = client
    .channel(channelName)
    .on(
      'postgres_changes',
      {
        event: '*',
        schema: 'public',
        table,
        ...(options.filter ? { filter: formatFilter(options.filter) } : {}),
      },
      () => {
        options.onChange();
      }
    )
    .subscribe((status) => {
      options.onStatus?.(status);
    });

  let timer: ReturnType<typeof setInterval> | null = null;
  if (pollIntervalMs > 0 && options.poll) {
    timer = setInterval(() => {
      void options.poll?.();
    }, pollIntervalMs);
  }

  return () => {
    if (timer) clearInterval(timer);
    if (channel) {
      void client.removeChannel(channel);
      channel = null;
    }
  };
}

/**
 * Format filter dang PostgREST cho realtime: `status=eq.ACTIVE`.
 * Chi ho tro toan so, chuoi va boolean — du cho 5 bang trong `contracts/`.
 */
function formatFilter(filter: Record<string, string | number | boolean>): string {
  return Object.entries(filter)
    .map(([column, value]) => {
      if (typeof value === 'number') return `${column}=eq.${value}`;
      if (typeof value === 'boolean') return `${column}=eq.${value}`;
      return `${column}=eq.${value}`;
    })
    .join('&');
}

/** Subscribe nhieu bang cung luc — dung khi dashboard can 2-3 nguon du lieu. */
export function subscribeToTables(
  client: SupabaseClient,
  tables: string[],
  options: SubscriptionOptions
): () => void {
  const unsubscribes = tables.map((table) =>
    subscribeToTable(client, table, {
      ...options,
      channelName: `${options.channelName ?? 'spot'}-${table}`,
    })
  );
  return () => {
    for (const off of unsubscribes) off();
  };
}

/** Re-export de app import tu mot noi. */
export { TABLES };
