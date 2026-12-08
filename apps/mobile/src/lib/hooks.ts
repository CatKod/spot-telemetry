/**
 * Hooks React Native cho `apps/mobile`.
 *
 * Tan dat du lieu khoi phan hien thi de UI doi ma khong phai sua logic.
 */

import { useCallback, useEffect, useState } from 'react';
import {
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

/** Tai du lieu dashboard theo chu ky (mac dinh 10 giay — cung chu ky heartbeat). */
export function useMobileDashboard(intervalMs = 10_000): AsyncState<MobileDashboardData> & {
  refresh: () => void;
} {
  const [state, setState] = useState<AsyncState<MobileDashboardData>>({
    data: null,
    loading: true,
    error: null,
  });
  const [nonce, setNonce] = useState(0);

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

  const refresh = useCallback(() => setNonce((n) => n + 1), []);
  return { ...state, refresh };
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
