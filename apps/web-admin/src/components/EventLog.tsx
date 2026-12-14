import { useMemo, useState } from 'react';
import type {
  GateActionTaken,
  GateDirection,
  GateEvent,
} from '@spot-telemetry/shared-types';
import { resolvePlateImageUrl } from '../lib/data.ts';

export interface EventLogProps {
  events: GateEvent[];
}

const DIRECTION_LABELS: Record<GateDirection, string> = {
  IN: 'Vào',
  OUT: 'Ra',
};

const ACTION_LABELS: Record<GateActionTaken, string> = {
  OPENED_AUTO: 'Tự động mở',
  OPENED_ADMIN: 'Admin mở cổng',
  DENIED_FULL: 'Bãi đầy',
  DENIED_MISMATCH: 'Lệch biển số',
};

function actionPillClass(action: GateActionTaken): string {
  switch (action) {
    case 'OPENED_AUTO':
      return 'status-pill--free';
    case 'OPENED_ADMIN':
      return 'status-pill--occupied';
    case 'DENIED_FULL':
      return 'status-pill--maintenance';
    case 'DENIED_MISMATCH':
      return 'status-pill--danger';
  }
}

function formatDateTime(iso: string): string {
  const date = new Date(iso);
  if (Number.isNaN(date.getTime())) {
    return '—';
  }
  return date.toLocaleString('vi-VN', {
    day: '2-digit',
    month: '2-digit',
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit',
  });
}

const PAGE_SIZE = 20;

export function EventLog({ events }: EventLogProps) {
  const [directionFilter, setDirectionFilter] = useState<'ALL' | GateDirection>('ALL');
  const [actionFilter, setActionFilter] = useState<'ALL' | GateActionTaken>('ALL');
  const [expandedImageId, setExpandedImageId] = useState<number | null>(null);
  const [page, setPage] = useState(1);

  const stats = useMemo(() => {
    let inCount = 0;
    let outCount = 0;
    let deniedCount = 0;
    for (const ev of events) {
      if (ev.direction === 'IN') {
        inCount += 1;
      } else {
        outCount += 1;
      }
      if (ev.action_taken === 'DENIED_FULL' || ev.action_taken === 'DENIED_MISMATCH') {
        deniedCount += 1;
      }
    }
    return { total: events.length, inCount, outCount, deniedCount };
  }, [events]);

  const filteredEvents = useMemo(() => {
    return events.filter((event) => {
      if (directionFilter !== 'ALL' && event.direction !== directionFilter) {
        return false;
      }
      if (actionFilter !== 'ALL' && event.action_taken !== actionFilter) {
        return false;
      }
      return true;
    });
  }, [events, directionFilter, actionFilter]);

  const totalPages = Math.max(1, Math.ceil(filteredEvents.length / PAGE_SIZE));
  const currentPage = Math.min(page, totalPages);
  const startIndex = (currentPage - 1) * PAGE_SIZE;
  const pagedEvents = useMemo(
    () => filteredEvents.slice(startIndex, startIndex + PAGE_SIZE),
    [filteredEvents, startIndex]
  );

  return (
    <section className="panel panel--events" aria-labelledby="events-heading">
      <div className="panel-head">
        <div>
          <h2 id="events-heading" className="panel-title">
            Lịch sử ra / vào cổng
          </h2>
          <p className="panel-subtitle">
            Thống kê lượt xe qua cổng kèm biển số nhận diện, mã thẻ RFID và kết quả xử lý.
          </p>
        </div>

        <div className="event-stats" aria-label="Thống kê nhanh lịch sử ra vào">
          <span className="mini-stat tabular">
            Vào: <strong>{stats.inCount}</strong>
          </span>
          <span className="mini-stat tabular">
            Ra: <strong>{stats.outCount}</strong>
          </span>
          <span className="mini-stat tabular">
            Từ chối: <strong>{stats.deniedCount}</strong>
          </span>
        </div>
      </div>

      <div className="log-filters">
        <label className="inline-filter" htmlFor="filter-direction">
          <span>Hướng</span>
          <select
            id="filter-direction"
            className="select"
            value={directionFilter}
            onChange={(e) => {
              setDirectionFilter(e.target.value as 'ALL' | GateDirection);
              setPage(1);
            }}
          >
            <option value="ALL">Tất cả hướng</option>
            <option value="IN">Vào</option>
            <option value="OUT">Ra</option>
          </select>
        </label>

        <label className="inline-filter" htmlFor="filter-action">
          <span>Kết quả</span>
          <select
            id="filter-action"
            className="select"
            value={actionFilter}
            onChange={(e) => {
              setActionFilter(e.target.value as 'ALL' | GateActionTaken);
              setPage(1);
            }}
          >
            <option value="ALL">Tất cả kết quả</option>
            <option value="OPENED_AUTO">Tự động mở</option>
            <option value="OPENED_ADMIN">Admin mở cổng</option>
            <option value="DENIED_FULL">Bãi đầy</option>
            <option value="DENIED_MISMATCH">Lệch biển số</option>
          </select>
        </label>
      </div>

      {filteredEvents.length === 0 ? (
        <div className="empty-state">
          {events.length === 0
            ? 'Chưa ghi nhận lượt ra/vào nào tại cổng.'
            : 'Không có sự kiện nào khớp với bộ lọc đã chọn.'}
        </div>
      ) : (
        <div className="event-table-wrap">
          <table className="event-table">
            <thead>
              <tr>
                <th>Thời gian</th>
                <th>Hướng</th>
                <th>Biển số</th>
                <th>Thẻ RFID</th>
                <th>Kết quả</th>
                <th>Ảnh</th>
              </tr>
            </thead>
            <tbody>
              {pagedEvents.map((event) => {
                const imageUrl = resolvePlateImageUrl(event.image_url);
                const isExpanded = expandedImageId === event.id;
                const isUnverified =
                  !event.detected_plate ||
                  event.detected_plate.trim().toUpperCase() === 'UNVERIFIED';

                const totalPages = Math.max(1, Math.ceil(filteredEvents.length / PAGE_SIZE));
  const currentPage = Math.min(page, totalPages);
  const startIndex = (currentPage - 1) * PAGE_SIZE;
  const pagedEvents = useMemo(
    () => filteredEvents.slice(startIndex, startIndex + PAGE_SIZE),
    [filteredEvents, startIndex]
  );

  return (
                  <tr key={event.id}>
                    <td className="tabular" data-label="Thời gian">
                      {formatDateTime(event.created_at)}
                    </td>
                    <td data-label="Hướng">
                      <span
                        className={`direction-badge direction-badge--${event.direction.toLowerCase()}`}
                      >
                        {DIRECTION_LABELS[event.direction]}
                      </span>
                    </td>
                    <td data-label="Biển số">
                      {isUnverified ? (
                        <span className="plate-tag plate-tag--unverified">
                          {event.detected_plate ?? 'Chưa rõ'}
                        </span>
                      ) : (
                        <span className="plate-tag tabular">
                          {event.detected_plate}
                        </span>
                      )}
                    </td>
                    <td className="tabular" data-label="Thẻ RFID">
                      {event.rfid_uid ?? '—'}
                    </td>
                    <td data-label="Kết quả">
                      <span className={`status-pill ${actionPillClass(event.action_taken)}`}>
                        {ACTION_LABELS[event.action_taken]}
                      </span>
                    </td>
                    <td data-label="Ảnh">
                      {imageUrl ? (
                        <div className="event-image-cell">
                          <button
                            type="button"
                            className="btn btn--sm btn--ghost"
                            onClick={() =>
                              setExpandedImageId(isExpanded ? null : event.id)
                            }
                          >
                            {isExpanded ? 'Ẩn ảnh' : 'Xem ảnh'}
                          </button>
                          {isExpanded ? (
                            <a
                              href={imageUrl}
                              target="_blank"
                              rel="noreferrer"
                              className="event-thumb-link"
                            >
                              <img
                                src={imageUrl}
                                alt={`Ảnh biển số sự kiện #${event.id}`}
                                className="event-thumb"
                              />
                            </a>
                          ) : null}
                        </div>
                      ) : (
                        <span className="muted">—</span>
                      )}
                    </td>
                  </tr>
                );
              })}
            </tbody>
          </table>

          <div
            style={{
              display: 'flex',
              alignItems: 'center',
              justifyContent: 'space-between',
              flexWrap: 'wrap',
              gap: '10px',
              marginTop: '12px',
              paddingTop: '12px',
              borderTop: '1px solid var(--border)',
            }}
          >
            <span className="muted tabular" style={{ fontSize: '0.85rem' }}>
              Hiển thị {startIndex + 1}–{Math.min(startIndex + PAGE_SIZE, filteredEvents.length)} /{' '}
              {filteredEvents.length} sự kiện (tối đa {PAGE_SIZE}/trang)
            </span>
            <div style={{ display: 'flex', alignItems: 'center', gap: '8px' }}>
              <button
                type="button"
                className="btn btn--sm btn--ghost"
                disabled={currentPage <= 1}
                onClick={() => setPage((p) => Math.max(1, p - 1))}
              >
                Trang trước
              </button>
              <span className="status-pill status-pill--neutral tabular">
                Trang {currentPage} / {totalPages}
              </span>
              <button
                type="button"
                className="btn btn--sm btn--ghost"
                disabled={currentPage >= totalPages}
                onClick={() => setPage((p) => Math.min(totalPages, p + 1))}
              >
                Trang sau
              </button>
            </div>
          </div>
        </div>
      )}
    </section>
  );
}
