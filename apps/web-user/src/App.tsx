import { useEffect, useState } from 'react';
import { useDashboard, useNow } from './lib/hooks.ts';
import { useTheme } from './lib/theme.ts';
import { ThemeToggle } from './components/ThemeToggle.tsx';
import { OverviewBanner } from './components/OverviewBanner.tsx';
import { SlotGrid } from './components/SlotGrid.tsx';
import { LookupForm } from './components/LookupForm.tsx';
import { SessionList } from './components/SessionList.tsx';
import { RecentEvents } from './components/RecentEvents.tsx';
import { HowToUse } from './components/HowToUse.tsx';

function formatClock(date: Date): string {
  return date.toLocaleTimeString('vi-VN', {
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit',
  });
}

function RefreshIcon() {
  return (
    <svg width="14" height="14" viewBox="0 0 24 24" fill="none" aria-hidden="true">
      <path
        d="M21 12a9 9 0 1 1-2.64-6.36M21 4v5h-5"
        stroke="currentColor"
        strokeWidth="2"
        strokeLinecap="round"
        strokeLinejoin="round"
      />
    </svg>
  );
}

export default function App() {
  const { theme, setTheme } = useTheme();
  const { data, loading, error, refresh, realtime } = useDashboard(10_000);
  const now = useNow(1000);
  const [lastSyncedAt, setLastSyncedAt] = useState<Date | null>(null);

  useEffect(() => {
    if (data) {
      setLastSyncedAt(new Date());
    }
  }, [data]);

  const overview = data?.overview ?? null;
  const slots = overview?.slots ?? [];
  const sessions = data?.sessions ?? [];
  const events = data?.events ?? [];

  let syncDotClass = 'sync-dot';
  let syncLabel = lastSyncedAt
    ? `Đồng bộ ${formatClock(lastSyncedAt)}`
    : 'Đang kết nối dữ liệu…';

  if (error) {
    syncDotClass = 'sync-dot sync-dot--error';
    syncLabel = 'Mất kết nối dữ liệu';
  } else if (loading) {
    syncDotClass = 'sync-dot sync-dot--loading';
    syncLabel = lastSyncedAt ? 'Đang làm mới…' : 'Đang tải dữ liệu…';
  }

  return (
    <div className="app-shell">
      <header className="app-header">
        <div className="brand-group">
          <img
            src="/favicon.svg"
            alt="Spot Telemetry"
            width={44}
            height={44}
            className="brand-mark"
            style={{ background: 'transparent' }}
          />
          <div>
            <h1 className="brand-title">Spot Telemetry</h1>
            <p className="brand-subtitle">Bãi đỗ xe thông minh 10 ô · Tra cứu chỗ trống & xe đang gửi</p>
          </div>
        </div>

        <div className="header-controls">
          <span className="sync-pill" aria-live="polite">
            <span className={syncDotClass} aria-hidden="true" />
            <span className="tabular">{syncLabel}</span>
          </span>

          {realtime.live ? (
            <span className="live-badge" title="Đang nhận dữ liệu trực tiếp từ Supabase Realtime">
              <span className="live-badge-dot" aria-hidden="true" />
              Trực tiếp
            </span>
          ) : null}

          <ThemeToggle theme={theme} onChange={setTheme} />

          <button type="button" className="btn" onClick={refresh} disabled={loading}>
            <RefreshIcon />
            <span>{loading ? 'Đang tải…' : 'Làm mới'}</span>
          </button>
        </div>
      </header>

      {error && (
        <div className="alert alert--error" role="alert">
          <div className="alert-body">
            <p className="alert-title">Không thể tải dữ liệu bãi đỗ</p>
            <p className="alert-text">{error}</p>
          </div>
          <button type="button" className="btn" onClick={refresh}>
            Thử lại
          </button>
        </div>
      )}

      <main className="content-column">
        <OverviewBanner overview={overview} loading={loading} />
        <SlotGrid slots={slots} loading={loading} />

        <div className="content-grid">
          <div className="content-column">
            <LookupForm now={now} />
            <SessionList sessions={sessions} now={now} loading={loading} />
          </div>

          <div className="content-column">
            <RecentEvents events={events} loading={loading} />
            <HowToUse />
          </div>
        </div>
      </main>

      <footer className="app-footer">
        <span>Spot Telemetry · Hệ thống bãi đỗ xe thông minh 10 ô (RFID + ESP32-CAM)</span>
        <span>Tự động đồng bộ Realtime + dự phòng mỗi 10 giây</span>
      </footer>
    </div>
  );
}
