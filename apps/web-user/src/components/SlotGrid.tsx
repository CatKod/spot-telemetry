import type { SlotStatus } from '@spot-telemetry/shared-types';
import type { ParkingOverview } from '../lib/data.ts';

type OverviewSlot = ParkingOverview['slots'][number];

interface SlotGridProps {
  slots: ParkingOverview['slots'];
  loading: boolean;
}

const STATUS_LABEL: Record<SlotStatus, string> = {
  FREE: 'Trống',
  OCCUPIED: 'Đang đỗ',
  MAINTENANCE: 'Bảo trì',
};

const STATUS_CLASS: Record<SlotStatus, string> = {
  FREE: 'slot-bay--free',
  OCCUPIED: 'slot-bay--occupied',
  MAINTENANCE: 'slot-bay--maintenance',
};

function LockIcon() {
  return (
    <svg
      width="12"
      height="12"
      viewBox="0 0 16 16"
      fill="none"
      aria-hidden="true"
    >
      <path
        d="M5 7V5a3 3 0 1 1 6 0v2"
        stroke="currentColor"
        strokeWidth="1.75"
        strokeLinecap="round"
      />
      <rect
        x="3.25"
        y="7"
        width="9.5"
        height="7"
        rx="1.75"
        stroke="currentColor"
        strokeWidth="1.75"
      />
    </svg>
  );
}

function renderBay(slot: OverviewSlot, rowVariant: 'row1' | 'row2') {
  const statusLabel = STATUS_LABEL[slot.status];
  const bayClass = `slot-bay slot-bay--${rowVariant} ${STATUS_CLASS[slot.status]}`;
  const ariaText = `Ô số ${slot.slot_number}, trạng thái ${statusLabel}${slot.is_locked ? ', đang bị khóa' : ''}`;

  return (
    <div
      key={slot.slot_number}
      className={bayClass}
      role="listitem"
      aria-label={ariaText}
    >
      <span className="slot-led" aria-hidden="true" />
      {slot.is_locked && (
        <span className="slot-lock-badge" title="Ô đang bị khóa" aria-label="Ô đang bị khóa">
          <LockIcon />
        </span>
      )}
      <span className="slot-number">Ô {slot.slot_number}</span>
      <span className="slot-status-text">{statusLabel}</span>
    </div>
  );
}

export function SlotGrid({ slots, loading }: SlotGridProps) {
  const row1 = [...slots]
    .filter((slot) => slot.row_group === 1)
    .sort((a, b) => a.slot_number - b.slot_number);

  const row2 = [...slots]
    .filter((slot) => slot.row_group === 2)
    .sort((a, b) => a.slot_number - b.slot_number);

  const hasSlots = slots.length > 0;

  return (
    <section className="panel" aria-labelledby="slot-grid-heading">
      <div className="panel-header">
        <h2 id="slot-grid-heading" className="panel-title">
          Sơ đồ 10 ô đỗ theo thời gian thực
        </h2>
        <div className="lot-legend" aria-label="Chú thích màu trạng thái">
          <span className="lot-legend-item">
            <span className="legend-dot legend-dot--free" aria-hidden="true" />
            Trống
          </span>
          <span className="lot-legend-item">
            <span className="legend-dot legend-dot--occupied" aria-hidden="true" />
            Đang đỗ
          </span>
          <span className="lot-legend-item">
            <span className="legend-dot legend-dot--maint" aria-hidden="true" />
            Bảo trì
          </span>
          <span className="lot-legend-item">
            <LockIcon />
            Đang khóa
          </span>
        </div>
      </div>

      {loading && !hasSlots ? (
        <div className="lot-schematic" aria-busy="true" aria-label="Đang tải sơ đồ ô đỗ">
          <div className="lot-row">
            {[1, 2, 3, 4, 5].map((n) => (
              <div key={n} className="slot-skeleton" />
            ))}
          </div>
          <div className="lot-aisle">
            <span className="lot-aisle-dash" aria-hidden="true" />
            <span>Lối xe di chuyển</span>
            <span className="lot-aisle-dash" aria-hidden="true" />
          </div>
          <div className="lot-row">
            {[6, 7, 8, 9, 10].map((n) => (
              <div key={n} className="slot-skeleton" />
            ))}
          </div>
        </div>
      ) : !hasSlots ? (
        <p className="empty-state">
          Chưa nhận được dữ liệu cảm biến ô đỗ. Vui lòng thử làm mới sau vài giây.
        </p>
      ) : (
        <div className="lot-schematic">
          <div className="lot-row-block">
            <span className="lot-row-label">Hàng 1 (Ô 1 – 5)</span>
            <div className="lot-row" role="list" aria-label="Hàng 1 gồm các ô từ 1 đến 5">
              {row1.map((slot) => renderBay(slot, 'row1'))}
            </div>
          </div>

          <div className="lot-aisle" aria-hidden="true">
            <span className="lot-aisle-dash" />
            <span>Lối xe di chuyển</span>
            <span className="lot-aisle-dash" />
          </div>

          <div className="lot-row-block">
            <div className="lot-row" role="list" aria-label="Hàng 2 gồm các ô từ 6 đến 10">
              {row2.map((slot) => renderBay(slot, 'row2'))}
            </div>
            <span className="lot-row-label">Hàng 2 (Ô 6 – 10)</span>
          </div>
        </div>
      )}
    </section>
  );
}

export default SlotGrid;
