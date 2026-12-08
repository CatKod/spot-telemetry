import type { SessionStatus } from '@spot-telemetry/shared-types';
import { estimateFee, formatDuration, formatFee, type ParkingSession } from '../lib/data.ts';

interface SessionCardProps {
  session: ParkingSession;
  now: Date;
}

interface SessionListProps {
  sessions: ParkingSession[];
  now: Date;
  loading: boolean;
}

const SESSION_STATUS_LABEL: Record<SessionStatus, string> = {
  ACTIVE: 'Đang gửi',
  COMPLETED: 'Đã hoàn tất',
  ALERT_MISMATCH: 'Lệch biển số',
  CANCELLED: 'Đã hủy',
};

function formatShortTime(iso: string): string {
  const date = new Date(iso);
  if (Number.isNaN(date.getTime())) return '—';
  return date.toLocaleString('vi-VN', {
    hour: '2-digit',
    minute: '2-digit',
    day: '2-digit',
    month: '2-digit',
  });
}

function maskRfid(uid: string): string {
  const clean = uid.trim().toUpperCase();
  if (clean.length <= 4) return clean || '—';
  return `••••${clean.slice(-4)}`;
}

function WarningIcon() {
  return (
    <svg
      width="16"
      height="16"
      viewBox="0 0 16 16"
      fill="none"
      aria-hidden="true"
      style={{ flexShrink: 0, marginTop: '1px' }}
    >
      <path
        d="M8 2.25 14.25 13.25H1.75L8 2.25Z"
        stroke="currentColor"
        strokeWidth="1.5"
        strokeLinejoin="round"
      />
      <path d="M8 6.25V9.5" stroke="currentColor" strokeWidth="1.5" strokeLinecap="round" />
      <circle cx="8" cy="11.5" r="0.8" fill="currentColor" />
    </svg>
  );
}

export function SessionCard({ session, now }: SessionCardProps) {
  const isMismatch = session.status === 'ALERT_MISMATCH';
  const isUnverified = !session.plate_verified;
  const hasFixedFee = session.fee_amount > 0;
  const displayedFee = hasFixedFee ? session.fee_amount : estimateFee(session.time_in, now);

  let cardClass = 'session-card';
  if (isMismatch) {
    cardClass = 'session-card session-card--mismatch';
  } else if (isUnverified) {
    cardClass = 'session-card session-card--alert';
  }

  let chipClass = 'status-chip status-chip--active';
  if (isMismatch) {
    chipClass = 'status-chip status-chip--danger';
  } else if (isUnverified) {
    chipClass = 'status-chip status-chip--warn';
  } else if (session.status !== 'ACTIVE') {
    chipClass = 'status-chip status-chip--neutral';
  }

  return (
    <article className={cardClass}>
      <div className="session-card-top">
        <div className="session-identity">
          {session.plate_in ? (
            <span className="plate-tag">{session.plate_in}</span>
          ) : (
            <span className="plate-tag plate-tag--empty">Chưa đọc được biển số</span>
          )}
          <span className="rfid-tag" title="4 ký tự cuối thẻ RFID">
            Thẻ {maskRfid(session.rfid_uid)}
          </span>
        </div>

        <span className={chipClass}>{SESSION_STATUS_LABEL[session.status]}</span>
      </div>

      <div className="session-metrics">
        <div className="metric-item">
          <span className="metric-label">Giờ vào</span>
          <span className="metric-value">{formatShortTime(session.time_in)}</span>
        </div>
        <div className="metric-item">
          <span className="metric-label">Thời gian gửi</span>
          <span className="metric-value">{formatDuration(session.time_in, now)}</span>
        </div>
        <div className="metric-item">
          <span className="metric-label">{hasFixedFee ? 'Phí gửi xe' : 'Phí tạm tính'}</span>
          <span className="metric-value metric-value--fee">{formatFee(displayedFee)}</span>
        </div>
      </div>

      {isMismatch && (
        <div className="session-warning session-warning--danger" role="alert">
          <WarningIcon />
          <span>
            Cảnh báo lệch biển số tại cổng
            {session.plate_out ? ` (biển số ra: ${session.plate_out})` : ''}. Vui lòng giữ thẻ RFID
            và liên hệ quản trị viên để xác minh.
          </span>
        </div>
      )}

      {!isMismatch && isUnverified && (
        <div className="session-warning session-warning--warn" role="status">
          <WarningIcon />
          <span>
            Biển số chưa được xác thực tự động. Nhân viên trực có thể cần kiểm tra đối chiếu khi xe
            rời bãi.
          </span>
        </div>
      )}
    </article>
  );
}

export function SessionList({ sessions, now, loading }: SessionListProps) {
  return (
    <section className="panel" aria-labelledby="active-sessions-heading">
      <div className="panel-header">
        <h2 id="active-sessions-heading" className="panel-title">
          Xe đang gửi trong bãi
        </h2>
        <span className="panel-meta">
          {sessions.length > 0 ? `${sessions.length} phiên hoạt động` : 'Không có xe đang gửi'}
        </span>
      </div>

      {loading && sessions.length === 0 ? (
        <p className="empty-state" aria-busy="true">
          Đang tải danh sách xe đang gửi…
        </p>
      ) : sessions.length === 0 ? (
        <p className="empty-state">Hiện chưa có phiên gửi xe nào đang hoạt động.</p>
      ) : (
        <ul className="session-list">
          {sessions.map((session) => (
            <li key={session.id}>
              <SessionCard session={session} now={now} />
            </li>
          ))}
        </ul>
      )}
    </section>
  );
}

export default SessionList;
