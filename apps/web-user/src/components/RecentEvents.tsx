import type { GateActionTaken, GateDirection } from '@spot-telemetry/shared-types';
import type { GateEvent } from '../lib/data.ts';

interface RecentEventsProps {
  events: GateEvent[];
  loading: boolean;
}

const ACTION_LABEL: Record<GateActionTaken, string> = {
  OPENED_AUTO: 'Tự động mở',
  OPENED_ADMIN: 'Admin mở cổng',
  DENIED_FULL: 'Bãi đầy',
  DENIED_MISMATCH: 'Lệch biển số',
};

const ACTION_CHIP_CLASS: Record<GateActionTaken, string> = {
  OPENED_AUTO: 'status-chip status-chip--active',
  OPENED_ADMIN: 'status-chip status-chip--warn',
  DENIED_FULL: 'status-chip status-chip--danger',
  DENIED_MISMATCH: 'status-chip status-chip--danger',
};

const DIRECTION_LABEL: Record<GateDirection, string> = {
  IN: 'Vào cổng',
  OUT: 'Ra cổng',
};

function formatEventTime(iso: string): string {
  const date = new Date(iso);
  if (Number.isNaN(date.getTime())) return '—';
  return date.toLocaleString('vi-VN', {
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit',
    day: '2-digit',
    month: '2-digit',
  });
}

function maskRfid(uid: string | null): string | null {
  if (!uid) return null;
  const clean = uid.trim().toUpperCase();
  if (!clean) return null;
  return clean.length <= 4 ? clean : `••••${clean.slice(-4)}`;
}

export function RecentEvents({ events, loading }: RecentEventsProps) {
  return (
    <section className="panel" aria-labelledby="recent-events-heading">
      <div className="panel-header">
        <h2 id="recent-events-heading" className="panel-title">
          Sự kiện cổng gần nhất
        </h2>
        <span className="panel-meta">
          {events.length > 0 ? `${events.length} lượt gần đây` : 'Chưa có lượt nào'}
        </span>
      </div>

      {loading && events.length === 0 ? (
        <p className="empty-state" aria-busy="true">
          Đang tải nhật ký cổng…
        </p>
      ) : events.length === 0 ? (
        <p className="empty-state">Chưa ghi nhận sự kiện quẹt thẻ nào tại cổng.</p>
      ) : (
        <ul className="event-list">
          {events.map((event) => {
            const rfidLabel = maskRfid(event.rfid_uid);
            const directionClass =
              event.direction === 'IN'
                ? 'direction-badge direction-badge--in'
                : 'direction-badge direction-badge--out';

            return (
              <li key={event.id} className="event-item">
                <div className="event-top">
                  <div className="event-left">
                    <span className={directionClass}>{DIRECTION_LABEL[event.direction]}</span>
                    {event.detected_plate ? (
                      <span className="plate-tag">{event.detected_plate}</span>
                    ) : (
                      <span className="plate-tag plate-tag--empty">Chưa nhận diện biển số</span>
                    )}
                  </div>

                  <span className={ACTION_CHIP_CLASS[event.action_taken]}>
                    {ACTION_LABEL[event.action_taken]}
                  </span>
                </div>

                <div className="event-meta">
                  <span>{rfidLabel ? `Thẻ ${rfidLabel}` : 'Không có mã thẻ RFID'}</span>
                  <time dateTime={event.created_at}>{formatEventTime(event.created_at)}</time>
                </div>
              </li>
            );
          })}
        </ul>
      )}
    </section>
  );
}

export default RecentEvents;
