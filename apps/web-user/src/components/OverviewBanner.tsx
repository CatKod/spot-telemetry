import type { ParkingOverview } from '../lib/data.ts';

interface OverviewBannerProps {
  overview: ParkingOverview | null;
  loading: boolean;
}

export function OverviewBanner({ overview, loading }: OverviewBannerProps) {
  if (loading && !overview) {
    return (
      <section
        className="overview-banner overview-banner--loading"
        aria-label="Trạng thái tổng quan bãi đỗ"
        aria-busy="true"
      >
        <div className="overview-top">
          <p className="overview-count">Đang tải trạng thái bãi đỗ…</p>
          <span className="status-chip status-chip--neutral">Đang đồng bộ</span>
        </div>
        <div className="overview-bar-track" aria-hidden="true">
          <div className="overview-bar-fill" style={{ width: '0%' }} />
        </div>
      </section>
    );
  }

  if (!overview) {
    return (
      <section className="overview-banner overview-banner--loading" aria-label="Trạng thái tổng quan bãi đỗ">
        <div className="overview-top">
          <p className="overview-count">Chưa có dữ liệu bãi đỗ</p>
          <span className="status-chip status-chip--neutral">Chờ kết nối</span>
        </div>
      </section>
    );
  }

  const totalSlots = overview.totalSlots > 0 ? overview.totalSlots : 10;
  const freeCount = overview.freeCount;
  const occupiedCount = overview.slots.filter((slot) => slot.status === 'OCCUPIED').length;
  const maintenanceCount = overview.slots.filter((slot) => slot.status === 'MAINTENANCE').length;
  const lockedCount = overview.slots.filter((slot) => slot.is_locked).length;
  const usedRatio = Math.min(100, Math.max(0, Math.round(((totalSlots - freeCount) / totalSlots) * 100)));

  return (
    <section
      className={overview.full ? 'overview-banner overview-banner--full' : 'overview-banner'}
      aria-label="Trạng thái tổng quan bãi đỗ"
    >
      <div className="overview-top">
        <p className="overview-count">
          Còn trống:{' '}
          <span className="overview-count-accent">
            {freeCount} / {totalSlots}
          </span>
        </p>

        {overview.full ? (
          <span className="overview-pill overview-pill--full" role="status">
            FULL — Bãi đã đầy
          </span>
        ) : (
          <span className="overview-pill" role="status">
            Đang nhận xe
          </span>
        )}
      </div>

      {overview.full && (
        <p className="overview-full-notice" role="alert">
          Bãi đã hết chỗ trống. Cổng vào tạm ngừng tự động mở cho đến khi có xe rời bãi.
        </p>
      )}

      <div
        className="overview-bar-track"
        role="progressbar"
        aria-label="Tỷ lệ lấp đầy bãi đỗ"
        aria-valuenow={usedRatio}
        aria-valuemin={0}
        aria-valuemax={100}
      >
        <div className="overview-bar-fill" style={{ width: `${usedRatio}%` }} />
      </div>

      <div className="overview-stats">
        <span className="overview-stat">
          <span className="legend-dot legend-dot--free" aria-hidden="true" />
          Trống: <strong>{freeCount}</strong>
        </span>
        <span className="overview-stat">
          <span className="legend-dot legend-dot--occupied" aria-hidden="true" />
          Đang đỗ: <strong>{occupiedCount}</strong>
        </span>
        <span className="overview-stat">
          <span className="legend-dot legend-dot--maint" aria-hidden="true" />
          Bảo trì: <strong>{maintenanceCount}</strong>
        </span>
        {lockedCount > 0 && (
          <span className="overview-stat">
            Đang khóa: <strong>{lockedCount}</strong>
          </span>
        )}
      </div>
    </section>
  );
}

export default OverviewBanner;
