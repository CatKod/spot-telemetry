import { useEffect, useState } from 'react';
import { useDashboard, useNow } from './lib/hooks.ts';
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

export default function App() {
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
    ? `Cập nhật lúc ${formatClock(lastSyncedAt)}`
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
          <div className="brand-mark" aria-hidden="true">
            P
          </div>
          <div>
            <h1 className="brand-title">Bãi đỗ xe thông minh</h1>
            <p className="brand-subtitle">Trạng thái chỗ trống và tra cứu xe đang gửi</p>
          </div>
        </div>

        <div className="header-controls">
          <span className="sync-status" aria-live="polite">
            <span className={syncDotClass} aria-hidden="true" />
            <span>{syncLabel}</span>
          </span>
          {realtime.live ? (
            <span className="live-badge" title="Đang nhận dữ liệu trực tiếp từ Supabase Realtime">
              ● Kết nối trực tiếp
            </span>
          ) : null}
          <button type="button" className="btn" onClick={refresh} disabled={loading}>
            {loading ? 'Đang tải…' : 'Làm mới'}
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
        <span>Spot Telemetry — Bãi đỗ xe tự động 10 ô</span>
        <span>Tự động cập nhật mỗi 10 giây</span>
      </footer>
    </div>
  );
}
