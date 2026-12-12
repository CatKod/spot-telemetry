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
    <svg width="12" height="12" viewBox="0 0 16 16" fill="none" aria-hidden="true">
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

function CarTopIcon() {
  return (
    <svg width="34" height="20" viewBox="0 0 36 20" fill="none" aria-hidden="true">
      <rect
        x="2"
        y="3"
        width="32"
        height="14"
        rx="5"
        fill="currentColor"
        fillOpacity="0.18"
        stroke="currentColor"
        strokeWidth="1.6"
      />
      <rect
        x="9"
        y="5.5"
        width="16"
        height="9"
        rx="2.5"
        fill="currentColor"
        fillOpacity="0.28"
      />
      <path d="M27.5 6.2V13.8" stroke="currentColor" strokeWidth="1.5" strokeLinecap="round" />
    </svg>
  );
}

function CheckFreeIcon() {
  return (
    <svg width="18" height="18" viewBox="0 0 24 24" fill="none" aria-hidden="true">
      <circle cx="12" cy="12" r="9" stroke="currentColor" strokeWidth="1.75" strokeOpacity="0.45" />
      <path
        d="M8.5 12.2 10.9 14.6 15.8 9.7"
        stroke="currentColor"
        strokeWidth="2"
        strokeLinecap="round"
        strokeLinejoin="round"
      />
    </svg>
  );
}

function WrenchIcon() {
  return (
    <svg width="18" height="18" viewBox="0 0 24 24" fill="none" aria-hidden="true">
      <path
        d="M14.7 6.3a4.5 4.5 0 0 0-5.9 5.9l-4.6 4.6a1.5 1.5 0 0 0 2.1 2.1l4.6-4.6a4.5 4.5 0 0 0 5.9-5.9l-2.3 2.3-2.1-2.1 2.3-2.3Z"
        stroke="currentColor"
        strokeWidth="1.75"
        strokeLinecap="round"
        strokeLinejoin="round"
      />
    </svg>
  );
}

function renderBay(slot: OverviewSlot, rowVariant: 'row1' | 'row2') {
  const statusLabel = STATUS_LABEL[slot.status];
  const bayClass = `slot-bay slot-bay--${rowVariant} ${STATUS_CLASS[slot.status]}`;
  const ariaText = `Ô số ${slot.slot_number}, trạng thái ${statusLabel}${slot.is_locked ? ', đang bị khóa' : ''}`;

  return (
    <div key={slot.slot_number} className={bayClass} role="listitem" aria-label={ariaText}>
      <span className="slot-led" aria-hidden="true" />
      {slot.is_locked && (
        <span className="slot-lock-badge" title="Ô đang bị khóa" aria-label="Ô đang bị khóa">
          <LockIcon />
        </span>
      )}

      <span className="slot-number">Ô {String(slot.slot_number).padStart(2, '0')}</span>

      <div className="slot-visual" aria-hidden="true">
        {slot.status === 'OCCUPIED' ? (
          <CarTopIcon />
        ) : slot.status === 'MAINTENANCE' ? (
          <WrenchIcon />
        ) : (
          <CheckFreeIcon />
        )}
      </div>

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
        <div>
          <h2 id="slot-grid-heading" className="panel-title">
            Sơ đồ 10 ô đỗ theo thời gian thực
          </h2>
          <p className="panel-meta">Bố cục 2 dãy cảm biến hồng ngoại (IR 01–05 &amp; IR 06–10)</p>
        </div>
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
            <span className="lot-aisle-gate">CỔNG VÀO / RA</span>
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
            <div className="lot-row-label">
              <span>Dãy 1 — Cảm biến IR 1</span>
              <span className="tabular">Ô 01 – Ô 05</span>
            </div>
            <div className="lot-row" role="list" aria-label="Hàng 1 gồm các ô từ 1 đến 5">
              {row1.map((slot) => renderBay(slot, 'row1'))}
            </div>
          </div>

          <div className="lot-aisle" aria-hidden="true">
            <span className="lot-aisle-gate">CỔNG RFID · CAM</span>
            <span className="lot-aisle-dash" />
            <span>Lối xe di chuyển</span>
            <span className="lot-aisle-dash" />
          </div>

          <div className="lot-row-block">
            <div className="lot-row" role="list" aria-label="Hàng 2 gồm các ô từ 6 đến 10">
              {row2.map((slot) => renderBay(slot, 'row2'))}
            </div>
            <div className="lot-row-label">
              <span>Dãy 2 — Cảm biến IR 2</span>
              <span className="tabular">Ô 06 – Ô 10</span>
            </div>
          </div>
        </div>
      )}
    </section>
  );
}

export default SlotGrid;
