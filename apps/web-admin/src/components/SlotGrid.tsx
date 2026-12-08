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
          <div className="bay-lane-mark" />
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
            Theo dõi trạng thái cảm biến theo hai dãy và khóa bảo trì từng ô khi cần thiết.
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
          {isFull ? (
            <span className="status-pill status-pill--danger">Bãi đầy</span>
          ) : null}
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
              <span>Dãy 1</span>
              <span className="lot-row-range tabular">Ô 01 – Ô 05</span>
            </div>
            <div className="bay-grid">{row1.map(renderSlotBay)}</div>
          </div>

          <div className="lot-aisle" aria-hidden="true">
            <span>Lối lưu thông nội bộ</span>
          </div>

          <div className="lot-row-block">
            <div className="lot-row-label">
              <span>Dãy 2</span>
              <span className="lot-row-range tabular">Ô 06 – Ô 10</span>
            </div>
            <div className="bay-grid">{row2.map(renderSlotBay)}</div>
          </div>
        </div>
      )}
    </section>
  );
}
