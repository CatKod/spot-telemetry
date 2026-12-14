/**
 * Hooks React cho `apps/web-user`.
 *
 * Nguyen tac: hook chi lo *trang thai + tai du lieu*. Phan hien thi (markup,
 * CSS) tach rieng o `components/` de co the doi lai ma khong phai sua logic.
 */

import { useCallback, useEffect, useRef, useState } from 'react';
import { subscribeToTables } from '@spot-telemetry/supabase-client/realtime';
import {
  getBrowserClient,
  loadUserDashboard,
  lookupActiveSession,
  type UserDashboardData,
  type ParkingOverview,
  type ParkingSession,
  type GateEvent,
} from '../lib/data.ts';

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
 * Tai du lieu dashboard theo chu ky `intervalMs` (mac dinh 10 giay — cung
 * chu ky heartbeat cua firmware).
 *
 * Polling la duong fallback chinh; realtime subscription (Supabase
 * `postgres_changes`) la duong nhanh — khi co thay doi o bang, hook fetch lai
 * ngay ma khong phai doi het chu ky.
 */
export function useDashboard(
  intervalMs = 10_000
): AsyncState<UserDashboardData> & { refresh: () => void; realtime: RealtimeState } {
  const [state, setState] = useState<AsyncState<UserDashboardData>>({
    data: null,
    loading: true,
    error: null,
  });
  const [nonce, setNonce] = useState(0);
  const [realtime, setRealtime] = useState<RealtimeState>({ status: 'connecting', live: false });

  useEffect(() => {
    let cancelled = false;
    setState((prev) => ({ ...prev, loading: true }));

    loadUserDashboard()
      .then((data) => {
        if (cancelled) return;
        setState({ data, loading: false, error: null });
      })
      .catch((err: unknown) => {
        if (cancelled) return;
        setState({
          data: null,
          loading: false,
          error: err instanceof Error ? err.message : 'Khong tai duoc du lieu.',
        });
      });

    return () => {
      cancelled = true;
    };
  }, [intervalMs, nonce]);

  useEffect(() => {
    if (!intervalMs || intervalMs <= 0) return;
    const timer = setInterval(() => setNonce((n) => n + 1), intervalMs);
    return () => clearInterval(timer);
  }, [intervalMs]);

  // Realtime: 3 bang du lieu cua trang chu. Poll van chay song song nen
  // khi websocket bi chan (proxy, mang hoc) van co du lieu.
  useEffect(() => {
    let unsubscribe: (() => void) | null = null;
    try {
      unsubscribe = subscribeToTables(
        getBrowserClient(),
        ['parking_slots', 'parking_sessions', 'gate_events'],
        {
          channelName: 'web-user',
          pollIntervalMs: 0,
          onChange: () => setNonce((n) => n + 1),
          onStatus: (status) =>
            setRealtime({ status, live: status === 'SUBSCRIBED' }),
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

/** Tra cuu phien dang gui theo bien so / 4 so cuoi the RFID. */
export function useSessionLookup() {
  const [state, setState] = useState<{
    sessions: ParkingSession[];
    error: string | null;
    searching: boolean;
  }>({ sessions: [], error: null, searching: false });

  const search = useCallback(async (input: { plate?: string; rfidSuffix?: string }) => {
    setState((prev) => ({ ...prev, searching: true }));
    const result = await lookupActiveSession(input);
    setState({ sessions: result.sessions, error: result.error, searching: false });
  }, []);

  const clear = useCallback(() => {
    setState({ sessions: [], error: null, searching: false });
  }, []);

  return { ...state, search, clear };
}

/** Dem nguoc 1 giay de dong ho thoi gian gui phia duoi. */
export function useNow(intervalMs = 1000): Date {
  const [now, setNow] = useState(() => new Date());
  const mounted = useRef(true);

  useEffect(() => {
    mounted.current = true;
    const timer = setInterval(() => {
      if (mounted.current) setNow(new Date());
    }, intervalMs);
    return () => {
      mounted.current = false;
      clearInterval(timer);
    };
  }, [intervalMs]);

  return now;
}

export type { ParkingOverview, ParkingSession, GateEvent };
