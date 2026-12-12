import type { ParkingOverview } from '../lib/data.ts';

interface OverviewBannerProps {
  overview: ParkingOverview | null;
  loading: boolean;
}

export function OverviewBanner({ overview, loading }: OverviewBannerProps) {
  if (loading && !overview) {
    return (
      <section
        className="overview-banner"
        aria-label="Trạng thái tổng quan bãi đỗ"
        aria-busy="true"
      >
        <div className="overview-hero-row">
          <div>
            <p className="overview-eyebrow">Trạng thái trực tiếp</p>
            <p className="overview-count-total">Đang tải dữ liệu bãi đỗ…</p>
          </div>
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
      <section className="overview-banner" aria-label="Trạng thái tổng quan bãi đỗ">
        <div className="overview-hero-row">
          <div>
            <p className="overview-eyebrow">Trạng thái trực tiếp</p>
            <p className="overview-count-total">Chưa có dữ liệu bãi đỗ</p>
          </div>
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
      <div className="overview-hero-row">
        <div>
          <p className="overview-eyebrow">Chỗ đỗ khả dụng hiện tại</p>
          <div className="overview-count">
            <span className="overview-count-big tabular">{freeCount}</span>
            <span className="overview-count-total tabular">/ {totalSlots} ô</span>
            <span className="overview-count-label">({usedRatio}% đã sử dụng)</span>
          </div>
        </div>

        {overview.full ? (
          <span className="overview-pill overview-pill--full" role="status">
            <span className="legend-dot legend-dot--occupied" aria-hidden="true" />
            FULL — Bãi đã đầy
          </span>
        ) : (
          <span className="overview-pill" role="status">
            <span className="legend-dot legend-dot--free" aria-hidden="true" />
            Đang tiếp nhận xe
          </span>
        )}
      </div>

      {overview.full && (
        <p className="overview-full-notice" role="alert">
          Bãi đã hết chỗ trống (10/10). Thanh chắn cổng vào tạm ngừng tự động mở cho đến khi có xe rời bãi.
        </p>
      )}

      <div className="overview-bar-wrap">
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
      </div>

      <div className="overview-stats-grid">
        <div className="overview-stat-card">
          <span className="overview-stat-label">
            <span className="legend-dot legend-dot--free" aria-hidden="true" />
            Ô trống
          </span>
          <strong className="overview-stat-value tabular">{freeCount}</strong>
        </div>

        <div className="overview-stat-card">
          <span className="overview-stat-label">
            <span className="legend-dot legend-dot--occupied" aria-hidden="true" />
            Đang đỗ
          </span>
          <strong className="overview-stat-value tabular">{occupiedCount}</strong>
        </div>

        <div className="overview-stat-card">
          <span className="overview-stat-label">
            <span className="legend-dot legend-dot--maint" aria-hidden="true" />
            Bảo trì
          </span>
          <strong className="overview-stat-value tabular">{maintenanceCount}</strong>
        </div>

        <div className="overview-stat-card">
          <span className="overview-stat-label">Ô đang khóa</span>
          <strong className="overview-stat-value tabular">{lockedCount}</strong>
        </div>
      </div>
    </section>
  );
}

export default OverviewBanner;
