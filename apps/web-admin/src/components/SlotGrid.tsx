import { useState } from 'react';
import type { ParkingSlot, SlotStatus } from '@spot-telemetry/shared-types';
import { setSlotMaintenance } from '../lib/data.ts';

export interface SlotGridProps {
  slots: ParkingSlot[];
  isFull: boolean;
  onSlotUpdated: () => Promise<void>;
}

const SLOT_STATUS_LABELS: Record<SlotStatus, string> = {
  FREE: 'Trống',
  OCCUPIED: 'Có xe',
  MAINTENANCE: 'Bảo trì',
};

function formatTime(iso: string): string {
  const date = new Date(iso);
  if (Number.isNaN(date.getTime())) {
    return '—';
  }
  return date.toLocaleTimeString('vi-VN', {
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit',
  });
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
      <rect x="9" y="5.5" width="16" height="9" rx="2.5" fill="currentColor" fillOpacity="0.28" />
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

export function SlotGrid({ slots, isFull, onSlotUpdated }: SlotGridProps) {
  const [busySlot, setBusySlot] = useState<number | null>(null);
  const [feedback, setFeedback] = useState<{
    kind: 'error' | 'success';
    text: string;
  } | null>(null);

  const sortedSlots = [...slots].sort((a, b) => a.slot_number - b.slot_number);
  const row1 = sortedSlots.filter((slot) => slot.row_group === 1);
  const row2 = sortedSlots.filter((slot) => slot.row_group === 2);

  async function handleToggleMaintenance(slot: ParkingSlot) {
    const nextLocked = !(slot.is_locked || slot.status === 'MAINTENANCE');
    setBusySlot(slot.slot_number);
    setFeedback(null);

    try {
      const result = await setSlotMaintenance(slot.slot_number, nextLocked);
      if (!result.ok) {
        setFeedback({
          kind: 'error',
          text:
            result.error ??
            `Không thể cập nhật trạng thái Ô ${slot.slot_number}. Vui lòng thử lại.`,
        });
        return;
      }

      setFeedback({
        kind: 'success',
        text: nextLocked
          ? `Đã chuyển Ô ${slot.slot_number} sang chế độ khóa bảo trì.`
          : `Đã mở khóa Ô ${slot.slot_number} trở lại hoạt động.`,
      });
      await onSlotUpdated();
    } catch (error) {
      const detail = error instanceof Error ? error.message : 'Lỗi kết nối máy chủ.';
      setFeedback({
        kind: 'error',
        text: `Không thể cập nhật Ô ${slot.slot_number}: ${detail}`,
      });
    } finally {
      setBusySlot(null);
    }
  }

  function renderSlotBay(slot: ParkingSlot) {
    const isMaintenance = slot.status === 'MAINTENANCE' || slot.is_locked;
    const isBusy = busySlot === slot.slot_number;
    const visualStatus: SlotStatus = isMaintenance ? 'MAINTENANCE' : slot.status;

    return (
      <article
        key={slot.slot_number}
        className={`bay-card bay-card--${visualStatus.toLowerCase()}`}
      >
        <div className="bay-card-top">
          <span className="bay-number tabular">
            Ô {String(slot.slot_number).padStart(2, '0')}
          </span>
          <span className={`status-pill status-pill--${visualStatus.toLowerCase()}`}>
            {SLOT_STATUS_LABELS[visualStatus]}
          </span>
        </div>

        <div className="bay-indicator" aria-hidden="true">
          {visualStatus === 'OCCUPIED' ? (
            <CarTopIcon />
          ) : visualStatus === 'MAINTENANCE' ? (
            <WrenchIcon />
          ) : (
            <CheckFreeIcon />
          )}
        </div>

        <div className="bay-meta">
          <span className="bay-updated tabular">
            Cập nhật {formatTime(slot.updated_at)}
          </span>
        </div>

        <button
          type="button"
          className={`btn btn--sm ${isMaintenance ? 'btn--ghost' : 'btn--warning'}`}
          disabled={isBusy}
          onClick={() => void handleToggleMaintenance(slot)}
        >
          {isBusy
            ? 'Đang cập nhật...'
            : isMaintenance
              ? 'Mở khóa ô'
              : 'Khóa bảo trì'}
        </button>
      </article>
    );
  }

  return (
    <section className="panel panel--slots" aria-labelledby="slots-heading">
      <div className="panel-head">
        <div>
          <h2 id="slots-heading" className="panel-title">
            Sơ đồ 10 ô đỗ xe trực tiếp
          </h2>
          <p className="panel-subtitle">
            Theo dõi 2 dãy cảm biến IR (Ô 01–05 &amp; Ô 06–10) và khóa/mở bảo trì từng ô tức thời.
          </p>
        </div>
        <div className="slot-legend" aria-label="Chú thích trạng thái ô">
          <span className="legend-item">
            <i className="legend-swatch legend-swatch--free" /> Trống
          </span>
          <span className="legend-item">
            <i className="legend-swatch legend-swatch--occupied" /> Có xe
          </span>
          <span className="legend-item">
            <i className="legend-swatch legend-swatch--maintenance" /> Bảo trì
          </span>
          {isFull ? <span className="status-pill status-pill--danger">Bãi đầy</span> : null}
        </div>
      </div>

      {feedback ? (
        <div
          className={`notice notice--${feedback.kind}`}
          role={feedback.kind === 'error' ? 'alert' : 'status'}
        >
          <span>{feedback.text}</span>
          <button
            type="button"
            className="notice-close"
            aria-label="Đóng thông báo"
            onClick={() => setFeedback(null)}
          >
            Đóng
          </button>
        </div>
      ) : null}

      {sortedSlots.length === 0 ? (
        <div className="empty-state">
          Chưa có dữ liệu trạng thái 10 ô đỗ. Hãy kiểm tra kết nối cơ sở dữ liệu hoặc bấm Làm mới.
        </div>
      ) : (
        <div className="lot-schematic">
          <div className="lot-row-block">
            <div className="lot-row-label">
              <span>Dãy 1 — Cảm biến IR 1</span>
              <span className="lot-row-range tabular">Ô 01 – Ô 05</span>
            </div>
            <div className="bay-grid">{row1.map(renderSlotBay)}</div>
          </div>

          <div className="lot-aisle" aria-hidden="true">
            <span className="lot-aisle-gate">CỔNG RFID · ESP32-CAM · SERVO</span>
            <span>Lối lưu thông nội bộ</span>
          </div>

          <div className="lot-row-block">
            <div className="lot-row-label">
              <span>Dãy 2 — Cảm biến IR 2</span>
              <span className="lot-row-range tabular">Ô 06 – Ô 10</span>
            </div>
            <div className="bay-grid">{row2.map(renderSlotBay)}</div>
          </div>
        </div>
      )}
    </section>
  );
}
