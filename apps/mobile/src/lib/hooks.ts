/**
 * Hooks React Native cho `apps/mobile`.
 *
 * Tan dat du lieu khoi phan hien thi de UI doi ma khong phai sua logic.
 */

import { useCallback, useEffect, useState } from 'react';
import { subscribeToTables } from '@spot-telemetry/supabase-client/realtime';
import {
  getClient,
  loadMobileDashboard,
  type MobileDashboardData,
  type ParkingOverview,
  type ParkingSession,
  type GateEvent,
} from './data.ts';

export interface AsyncState<T> {
  data: T | null;
  loading: boolean;
  error: string | null;
}

/** Trang thai kenh realtime — dung de hien thi dau "ket noi truc tiep". */
export interface RealtimeState {
  status: string;
  live: boolean;
}

/**
 * Tai du lieu dashboard theo chu ky (mac dinh 10 giay — cung chu ky heartbeat).
 *
 * Realtime subscription la duong nhanh; polling la fallback khi websocket
 * khong len duoc (mobile hay bi chan boi mang di dong).
 */
export function useMobileDashboard(
  intervalMs = 10_000
): AsyncState<MobileDashboardData> & {
  refresh: () => void;
  realtime: RealtimeState;
} {
  const [state, setState] = useState<AsyncState<MobileDashboardData>>({
    data: null,
    loading: true,
    error: null,
  });
  const [nonce, setNonce] = useState(0);
  const [realtime, setRealtime] = useState<RealtimeState>({ status: 'connecting', live: false });

  useEffect(() => {
    let cancelled = false;
    setState((prev) => ({ ...prev, loading: true }));

    loadMobileDashboard()
      .then((data) => {
        if (!cancelled) setState({ data, loading: false, error: null });
      })
      .catch((err: unknown) => {
        if (cancelled) return;
        setState({
          data: null,
          loading: false,
          error: err instanceof Error ? err.message : 'Không tải được dữ liệu.',
        });
      });

    return () => {
      cancelled = true;
    };
  }, [nonce]);

  useEffect(() => {
    if (!intervalMs || intervalMs <= 0) return;
    const timer = setInterval(() => setNonce((n) => n + 1), intervalMs);
    return () => clearInterval(timer);
  }, [intervalMs]);

  useEffect(() => {
    let unsubscribe: (() => void) | null = null;
    try {
      unsubscribe = subscribeToTables(
        getClient(),
        ['parking_slots', 'parking_sessions', 'gate_events'],
        {
          channelName: 'mobile',
          pollIntervalMs: 0,
          onChange: () => setNonce((n) => n + 1),
          onStatus: (status) => setRealtime({ status, live: status === 'SUBSCRIBED' }),
        }
      );
    } catch {
      setRealtime({ status: 'unavailable', live: false });
    }
    return () => {
      unsubscribe?.();
    };
  }, []);

  const refresh = useCallback(() => setNonce((n) => n + 1), []);
  return { ...state, refresh, realtime };
}

/** Dem nguoc 1 giay de dong ho thoi gian gui. */
export function useNow(intervalMs = 1000): Date {
  const [now, setNow] = useState(() => new Date());
  useEffect(() => {
    const timer = setInterval(() => setNow(new Date()), intervalMs);
    return () => clearInterval(timer);
  }, [intervalMs]);
  return now;
}

export type { ParkingOverview, ParkingSession, GateEvent };
