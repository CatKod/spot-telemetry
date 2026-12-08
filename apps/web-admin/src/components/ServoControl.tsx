import { useState } from 'react';
import type { GateCommandTransport } from '../lib/data.ts';

export interface ServoControlProps {
  transport: GateCommandTransport;
  onCommandSent: () => Promise<void>;
}

interface CommandFeedback {
  kind: 'error' | 'success';
  text: string;
  at: string;
}

function nowTimeLabel(): string {
  return new Date().toLocaleTimeString('vi-VN', {
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit',
  });
}

export function ServoControl({ transport, onCommandSent }: ServoControlProps) {
  const [operatorId, setOperatorId] = useState('web-admin');
  const [confirmOpen, setConfirmOpen] = useState(false);
  const [busyAction, setBusyAction] = useState<'OPEN_SERVO' | 'CLOSE_SERVO' | null>(null);
  const [feedback, setFeedback] = useState<CommandFeedback | null>(null);

  async function sendServoAction(action: 'OPEN_SERVO' | 'CLOSE_SERVO') {
    setBusyAction(action);
    setFeedback(null);

    try {
      const issuedBy = operatorId.trim() || 'web-admin';
      const result = await transport.send({
        action,
        issued_by: issuedBy,
      });

      if (!result.accepted) {
        setFeedback({
          kind: 'error',
          text:
            result.reason ??
            (action === 'OPEN_SERVO'
              ? 'Lệnh mở thanh chắn bị từ chối bởi thiết bị điều khiển.'
              : 'Lệnh đóng thanh chắn bị từ chối bởi thiết bị điều khiển.'),
          at: nowTimeLabel(),
        });
        return;
      }

      setConfirmOpen(false);
      setFeedback({
        kind: 'success',
        text:
          action === 'OPEN_SERVO'
            ? 'Đã gửi lệnh mở thanh chắn Servo từ xa.'
            : 'Đã gửi lệnh đóng thanh chắn Servo từ xa.',
        at: nowTimeLabel(),
      });
      await onCommandSent();
    } catch (error) {
      const detail =
        error instanceof Error ? error.message : 'Không thể kết nối tới bộ điều khiển cổng.';
      setFeedback({
        kind: 'error',
        text: `Không thể gửi lệnh điều khiển thanh chắn: ${detail}`,
        at: nowTimeLabel(),
      });
    } finally {
      setBusyAction(null);
    }
  }

  return (
    <section className="panel panel--servo" aria-labelledby="servo-heading">
      <div className="panel-head">
        <div>
          <h2 id="servo-heading" className="panel-title">
            Điều khiển thanh chắn (Servo)
          </h2>
          <p className="panel-subtitle">
            Đóng hoặc mở thanh chắn cổng từ xa. Thao tác mở yêu cầu xác nhận an toàn trước khi gửi.
          </p>
        </div>
      </div>

      <label className="field" htmlFor="servo-operator">
        <span>Người gửi lệnh</span>
        <input
          id="servo-operator"
          type="text"
          className="input"
          value={operatorId}
          disabled={busyAction !== null}
          onChange={(e) => setOperatorId(e.target.value)}
          placeholder="web-admin"
        />
      </label>

      <div className="servo-controls">
        <button
          type="button"
          className="btn btn--danger btn--lg"
          disabled={busyAction !== null || confirmOpen}
          onClick={() => setConfirmOpen(true)}
        >
          {busyAction === 'OPEN_SERVO' ? 'Đang mở thanh chắn...' : 'Mở thanh chắn'}
        </button>

        <button
          type="button"
          className="btn btn--secondary btn--lg"
          disabled={busyAction !== null}
          onClick={() => void sendServoAction('CLOSE_SERVO')}
        >
          {busyAction === 'CLOSE_SERVO' ? 'Đang đóng thanh chắn...' : 'Đóng thanh chắn'}
        </button>
      </div>

      {confirmOpen ? (
        <div
          className="confirm-bar"
          role="alertdialog"
          aria-label="Xác nhận mở thanh chắn Servo"
        >
          <p className="confirm-text">
            Thao tác này sẽ nâng thanh chắn vật lý tại cổng ngay lập tức. Xác nhận mở?
          </p>
          <div className="confirm-actions">
            <button
              type="button"
              className="btn btn--danger"
              disabled={busyAction !== null}
              onClick={() => void sendServoAction('OPEN_SERVO')}
            >
              {busyAction === 'OPEN_SERVO' ? 'Đang gửi lệnh...' : 'Xác nhận mở thanh chắn'}
            </button>
            <button
              type="button"
              className="btn btn--ghost"
              disabled={busyAction !== null}
              onClick={() => setConfirmOpen(false)}
            >
              Hủy
            </button>
          </div>
        </div>
      ) : null}

      {feedback ? (
        <div
          className={`notice notice--${feedback.kind}`}
          role={feedback.kind === 'error' ? 'alert' : 'status'}
        >
          <div>
            <strong>{feedback.kind === 'error' ? 'Thao tác thất bại' : 'Lệnh đã tiếp nhận'}</strong>
            <p className="notice-detail">{feedback.text}</p>
          </div>
          <span className="notice-time tabular">{feedback.at}</span>
        </div>
      ) : null}
    </section>
  );
}
