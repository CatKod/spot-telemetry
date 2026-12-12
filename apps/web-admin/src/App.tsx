import { useCallback, useEffect, useMemo, useState } from 'react';
import { subscribeToTables } from '@spot-telemetry/supabase-client/realtime';
import {
  createHttpGateCommandTransport,
  getBrowserClient,
  loadAdminDashboard,
  pickFallbackQueue,
} from './lib/data.ts';
import { useTheme } from './lib/theme.ts';
import { ThemeToggle } from './components/ThemeToggle.tsx';
import { DeviceHealth } from './components/DeviceHealth.tsx';
import { EventLog } from './components/EventLog.tsx';
import { FallbackQueue } from './components/FallbackQueue.tsx';
import { KpiRow } from './components/KpiRow.tsx';
import { RfidCards } from './components/RfidCards.tsx';
import { ServoControl } from './components/ServoControl.tsx';
import { SlotGrid } from './components/SlotGrid.tsx';

type DashboardData = Awaited<ReturnType<typeof loadAdminDashboard>>;

const AUTO_REFRESH_MS = 15_000;

function formatClock(date: Date | null): string {
  if (!date) {
    return 'Chưa đồng bộ';
  }
  return date.toLocaleTimeString('vi-VN', {
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit',
  });
}

export default function App() {
  const { theme, setTheme } = useTheme();
  const [dashboard, setDashboard] = useState<DashboardData | null>(null);
  const [loading, setLoading] = useState(true);
  const [refreshing, setRefreshing] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [lastUpdated, setLastUpdated] = useState<Date | null>(null);
  const [autoRefresh, setAutoRefresh] = useState(true);
  const [rfidRefreshSignal, setRfidRefreshSignal] = useState(0);
  const [realtimeLive, setRealtimeLive] = useState(false);

  const gateTransport = useMemo(() => createHttpGateCommandTransport(), []);

  const fetchDashboard = useCallback(async (mode: 'initial' | 'refresh') => {
    if (mode === 'initial') {
      setLoading(true);
    } else {
      setRefreshing(true);
    }
    setError(null);

    try {
      const data = await loadAdminDashboard();
      setDashboard(data);
      setLastUpdated(new Date());
    } catch (err) {
      const detail =
        err instanceof Error ? err.message : 'Không thể kết nối đến hệ thống dữ liệu.';
      setError(`Không thể tải dữ liệu bảng điều khiển: ${detail}`);
    } finally {
      setLoading(false);
      setRefreshing(false);
    }
  }, []);

  useEffect(() => {
    void fetchDashboard('initial');
  }, [fetchDashboard]);

  useEffect(() => {
    if (!autoRefresh) {
      return undefined;
    }
    const timer = window.setInterval(() => {
      void fetchDashboard('refresh');
    }, AUTO_REFRESH_MS);
    return () => window.clearInterval(timer);
  }, [autoRefresh, fetchDashboard]);

  const handleManualRefresh = useCallback(async () => {
    setRfidRefreshSignal((prev) => prev + 1);
    await fetchDashboard('refresh');
  }, [fetchDashboard]);

  const handleDataChanged = useCallback(async () => {
    await fetchDashboard('refresh');
  }, [fetchDashboard]);

  // Realtime: bay len khi co su kien cong, dong mo slot, hay heartbeat thay doi.
  // Polling 15 giay van chay song song lam fallback.
  useEffect(() => {
    let unsubscribe: (() => void) | null = null;
    try {
      unsubscribe = subscribeToTables(
        getBrowserClient(),
        ['parking_slots', 'parking_sessions', 'gate_events', 'device_status'],
        {
          channelName: 'web-admin',
          pollIntervalMs: 0,
          onChange: () => void fetchDashboard('refresh'),
          onStatus: (status) => setRealtimeLive(status === 'SUBSCRIBED'),
        },
      );
    } catch {
      setRealtimeLive(false);
    }
    return () => {
      unsubscribe?.();
    };
  }, [fetchDashboard]);

  const overview = dashboard?.overview ?? null;
  const slots = overview?.slots ?? [];
  const events = dashboard?.events ?? [];
  const devices = dashboard?.devices ?? [];
  const fallbackCount = useMemo(() => pickFallbackQueue(events).length, [events]);

  return (
    <div className="app-shell">
      <header className="topbar">
        <div className="topbar-brand">
          <img
            src="/favicon.svg"
            alt="Spot Telemetry Admin"
            width={44}
            height={44}
            className="brand-mark"
            style={{ background: 'transparent' }}
          />
          <div>
            <h1 className="app-title">Điều hành Spot Telemetry</h1>
            <p className="app-subtitle">
              Giám sát 10 ô đỗ, hàng đợi fallback ESP32-CAM, thanh chắn Servo và 4 bo mạch MCU
            </p>
          </div>
        </div>

        <div className="topbar-controls">
          <div className="sync-meta">
            <span
              className={`status-pill ${
                overview?.full ? 'status-pill--danger' : 'status-pill--free'
              }`}
            >
              {overview ? (overview.full ? 'Bãi đã đầy' : 'Bãi còn chỗ') : 'Đang đồng bộ'}
            </span>
            <span className="sync-time tabular">Đồng bộ: {formatClock(lastUpdated)}</span>
            {realtimeLive ? (
              <span className="live-badge">
                <span className="live-badge-dot" aria-hidden="true" />
                Trực tiếp
              </span>
            ) : null}
          </div>

          <ThemeToggle theme={theme} onChange={setTheme} />

          <div className="topbar-buttons">
            <button
              type="button"
              className={`btn btn--sm ${autoRefresh ? 'btn--ghost' : 'btn--secondary'}`}
              onClick={() => setAutoRefresh((prev) => !prev)}
            >
              {autoRefresh ? 'Tự làm mới: Bật' : 'Tự làm mới: Tắt'}
            </button>
            <button
              type="button"
              className="btn btn--sm btn--primary"
              disabled={refreshing || loading}
              onClick={() => void handleManualRefresh()}
            >
              {refreshing ? 'Đang làm mới...' : 'Làm mới'}
            </button>
          </div>
        </div>
      </header>

      <main className="main-container">
        {error ? (
          <div className="notice notice--error" role="alert">
            <div>
              <strong>Lỗi tải dữ liệu</strong>
              <p className="notice-detail">{error}</p>
            </div>
            <button
              type="button"
              className="btn btn--sm btn--ghost"
              onClick={() => void handleManualRefresh()}
            >
              Thử tải lại
            </button>
          </div>
        ) : null}

        {loading && !dashboard ? (
          <section className="panel loading-panel" aria-live="polite">
            <p className="loading-title">Đang kết nối hệ thống điều hành bãi đỗ xe...</p>
            <p className="loading-subtitle">
              Đang tải trạng thái 10 ô đỗ, nhật ký cổng và tín hiệu heartbeat của 4 MCU.
            </p>
          </section>
        ) : (
          <>
            <KpiRow
              slots={slots}
              freeCount={overview?.freeCount ?? 0}
              totalSlots={overview?.totalSlots ?? 10}
              events={events}
              fallbackCount={fallbackCount}
            />

            <SlotGrid
              slots={slots}
              isFull={overview?.full ?? false}
              onSlotUpdated={handleDataChanged}
            />

            <div className="workspace-grid">
              <div className="workspace-main">
                <FallbackQueue
                  events={events}
                  transport={gateTransport}
                  onResolved={handleDataChanged}
                />

                <EventLog events={events} />
              </div>

              <aside className="workspace-side" aria-label="Điều khiển và thiết bị">
                <ServoControl
                  transport={gateTransport}
                  onCommandSent={handleDataChanged}
                />

                <DeviceHealth devices={devices} />

                <RfidCards refreshSignal={rfidRefreshSignal} />
              </aside>
            </div>
          </>
        )}
      </main>
    </div>
  );
}
