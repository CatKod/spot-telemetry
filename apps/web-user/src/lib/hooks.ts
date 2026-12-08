/**
 * Hooks React cho `apps/web-user`.
 *
 * Nguyen tac: hook chi lo *trang thai + tai du lieu*. Phan hien thi (markup,
 * CSS) tach rieng o `components/` de co the doi lai ma khong phai sua logic.
 */

import { useCallback, useEffect, useRef, useState } from 'react';
import {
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

/**
 * Tai du lieu dashboard theo chu ky `intervalMs` (mac dinh 10 giay — cung
 * chu ky heartbeat cua firmware).
 */
export function useDashboard(intervalMs = 10_000): AsyncState<UserDashboardData> & { refresh: () => void } {
  const [state, setState] = useState<AsyncState<UserDashboardData>>({
    data: null,
    loading: true,
    error: null,
  });
  const [nonce, setNonce] = useState(0);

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

  const refresh = useCallback(() => setNonce((n) => n + 1), []);
  return { ...state, refresh };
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

  return { ...state, search };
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
