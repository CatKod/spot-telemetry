import type { GateEvent, ParkingSlot } from '@spot-telemetry/shared-types';

export interface KpiRowProps {
  slots: ParkingSlot[];
  freeCount: number;
  totalSlots: number;
  events: GateEvent[];
  fallbackCount: number;
}

export function KpiRow({
  slots,
  freeCount,
  totalSlots,
  events,
  fallbackCount,
}: KpiRowProps) {
  const occupiedCount = slots.filter((slot) => slot.status === 'OCCUPIED').length;
  const maintenanceCount = slots.filter(
    (slot) => slot.status === 'MAINTENANCE' || slot.is_locked,
  ).length;
  const computedFree =
    slots.length > 0
      ? slots.filter((slot) => slot.status === 'FREE' && !slot.is_locked).length
      : freeCount;

  const displayTotal = totalSlots > 0 ? totalSlots : slots.length || 10;

  return (
    <section className="kpi-strip" aria-label="Chỉ số tổng quan bãi đỗ xe">
      <article className="kpi-tile kpi-tile--free">
        <span className="kpi-label">Ô còn trống</span>
        <div className="kpi-value-row">
          <strong className="kpi-value tabular">{computedFree}</strong>
          <span className="kpi-unit tabular">/ {displayTotal} ô</span>
        </div>
        <p className="kpi-note">
          {computedFree === 0 ? 'Bãi hiện đã kín chỗ' : 'Sẵn sàng tiếp nhận xe vào'}
        </p>
      </article>

      <article className="kpi-tile kpi-tile--occupied">
        <span className="kpi-label">Đang có xe</span>
        <div className="kpi-value-row">
          <strong className="kpi-value tabular">{occupiedCount}</strong>
          <span className="kpi-unit tabular">xe</span>
        </div>
        <p className="kpi-note">Cảm biến đang ghi nhận có phương tiện</p>
      </article>

      <article className="kpi-tile kpi-tile--maintenance">
        <span className="kpi-label">Đang khóa / bảo trì</span>
        <div className="kpi-value-row">
          <strong className="kpi-value tabular">{maintenanceCount}</strong>
          <span className="kpi-unit tabular">ô</span>
        </div>
        <p className="kpi-note">
          {maintenanceCount === 0
            ? 'Tất cả ô đang hoạt động bình thường'
            : 'Tạm ngưng cấp chỗ cho các ô đã khóa'}
        </p>
      </article>

      <article
        className={`kpi-tile ${fallbackCount > 0 ? 'kpi-tile--alert' : 'kpi-tile--events'}`}
      >
        <span className="kpi-label">Sự kiện cổng gần đây</span>
        <div className="kpi-value-row">
          <strong className="kpi-value tabular">{events.length}</strong>
          <span className="kpi-unit">lượt</span>
        </div>
        <p className="kpi-note">
          {fallbackCount > 0
            ? `${fallbackCount} lượt đang chờ xử lý thủ công`
            : 'Không có cảnh báo chờ xử lý'}
        </p>
      </article>
    </section>
  );
}
