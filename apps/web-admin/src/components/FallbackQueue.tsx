import { useMemo, useState } from 'react';
import type { GateActionTaken, GateDirection, GateEvent } from '@spot-telemetry/shared-types';
import {
  annotateSession,
  correctSessionPlate,
  pickFallbackQueue,
  resolvePlateImageUrl,
  type GateCommandTransport,
} from '../lib/data.ts';

export interface FallbackQueueProps {
  events: GateEvent[];
  transport: GateCommandTransport;
  onResolved: () => Promise<void>;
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

function isUnverifiedPlate(plate: string | null): boolean {
  if (!plate) {
    return true;
  }
  const normalized = plate.trim().toUpperCase();
  return normalized === '' || normalized === 'UNVERIFIED';
}

interface QueueFeedback {
  kind: 'error' | 'success';
  text: string;
}

export function FallbackQueue({
  events,
  transport,
  onResolved,
}: FallbackQueueProps) {
  const queue = useMemo(() => pickFallbackQueue(events), [events]);

  const [plateInputs, setPlateInputs] = useState<Record<number, string>>({});
  const [noteInputs, setNoteInputs] = useState<Record<number, string>>({});
  const [confirmOverrideId, setConfirmOverrideId] = useState<number | null>(null);
  const [busyEventId, setBusyEventId] = useState<number | null>(null);
  const [brokenImages, setBrokenImages] = useState<Record<number, boolean>>({});
  const [itemFeedback, setItemFeedback] = useState<Record<number, QueueFeedback>>({});

  function getPlateDraft(event: GateEvent): string {
    if (event.id in plateInputs) {
      return plateInputs[event.id];
    }
    return isUnverifiedPlate(event.detected_plate) ? '' : (event.detected_plate ?? '');
  }

  function getNoteDraft(eventId: number): string {
    return noteInputs[eventId] ?? '';
  }

  function setFeedbackFor(eventId: number, feedback: QueueFeedback) {
    setItemFeedback((prev) => ({ ...prev, [eventId]: feedback }));
  }

  async function handleSavePlate(event: GateEvent) {
    if (!event.matched_session_id) {
      setFeedbackFor(event.id, {
        kind: 'error',
        text: 'Sự kiện này chưa gắn với phiên gửi xe nên không thể sửa biển số.',
      });
      return;
    }

    const plate = getPlateDraft(event).trim().toUpperCase();
    if (!plate) {
      setFeedbackFor(event.id, {
        kind: 'error',
        text: 'Vui lòng nhập biển số hợp lệ trước khi lưu.',
      });
      return;
    }

    const note = getNoteDraft(event.id).trim();
    setBusyEventId(event.id);

    try {
      const result = await correctSessionPlate(
        event.matched_session_id,
        plate,
        note || undefined,
      );
      if (!result.ok) {
        setFeedbackFor(event.id, {
          kind: 'error',
          text:
            result.error ??
            'Không thể cập nhật biển số cho phiên gửi xe. Vui lòng kiểm tra lại.',
        });
        return;
      }

      setFeedbackFor(event.id, {
        kind: 'success',
        text: `Đã cập nhật biển số thành ${plate}.`,
      });
      await onResolved();
    } catch (error) {
      const detail = error instanceof Error ? error.message : 'Lỗi kết nối máy chủ.';
      setFeedbackFor(event.id, {
        kind: 'error',
        text: `Lỗi khi sửa biển số: ${detail}`,
      });
    } finally {
      setBusyEventId(null);
    }
  }

  async function handleAnnotateOnly(event: GateEvent) {
    if (!event.matched_session_id) {
      setFeedbackFor(event.id, {
        kind: 'error',
        text: 'Sự kiện này chưa gắn với phiên gửi xe nên không thể lưu ghi chú.',
      });
      return;
    }

    const note = getNoteDraft(event.id).trim();
    if (!note) {
      setFeedbackFor(event.id, {
        kind: 'error',
        text: 'Vui lòng nhập nội dung ghi chú trước khi lưu.',
      });
      return;
    }

    setBusyEventId(event.id);
    try {
      const result = await annotateSession(event.matched_session_id, note);
      if (!result.ok) {
        setFeedbackFor(event.id, {
          kind: 'error',
          text: result.error ?? 'Không thể lưu ghi chú cho phiên gửi xe.',
        });
        return;
      }

      setNoteInputs((prev) => ({ ...prev, [event.id]: '' }));
      setFeedbackFor(event.id, {
        kind: 'success',
        text: 'Đã lưu ghi chú quản trị viên.',
      });
      await onResolved();
    } catch (error) {
      const detail = error instanceof Error ? error.message : 'Lỗi kết nối máy chủ.';
      setFeedbackFor(event.id, {
        kind: 'error',
        text: `Lỗi khi lưu ghi chú: ${detail}`,
      });
    } finally {
      setBusyEventId(null);
    }
  }

  async function handleConfirmOverride(event: GateEvent) {
    setBusyEventId(event.id);
    try {
      const response = await transport.send({
        action: 'OVERRIDE_ALLOW',
        session_id: event.matched_session_id,
        issued_by: 'web-admin',
      });

      if (!response.accepted) {
        setFeedbackFor(event.id, {
          kind: 'error',
          text:
            response.reason ??
            'Lệnh mở cổng ghi đè bị từ chối. Vui lòng kiểm tra trạng thái cổng.',
        });
        return;
      }

      setConfirmOverrideId(null);
      setFeedbackFor(event.id, {
        kind: 'success',
        text: 'Đã gửi lệnh xác nhận mở cổng (Override) thành công.',
      });
      await onResolved();
    } catch (error) {
      const detail = error instanceof Error ? error.message : 'Không thể kết nối bộ điều khiển cổng.';
      setFeedbackFor(event.id, {
        kind: 'error',
        text: `Gửi lệnh mở cổng (Override) thất bại: ${detail}`,
      });
    } finally {
      setBusyEventId(null);
    }
  }

  return (
    <section className="panel panel--fallback" aria-labelledby="fallback-heading">
      <div className="panel-head">
        <div>
          <h2 id="fallback-heading" className="panel-title">
            Hàng đợi xử lý cổng (Fallback)
          </h2>
          <p className="panel-subtitle">
            Kiểm tra ảnh ESP32-CAM, hiệu chỉnh biển số mờ (UNVERIFIED) và xác nhận mở cổng khi lệch biển số.
          </p>
        </div>
        <span
          className={`status-pill ${queue.length > 0 ? 'status-pill--danger' : 'status-pill--free'}`}
        >
          {queue.length > 0 ? `${queue.length} cần xử lý` : 'Hàng đợi trống'}
        </span>
      </div>

      {queue.length === 0 ? (
        <div className="empty-state">
          Hiện không có sự kiện lệch biển số hoặc biển số mờ cần can thiệp thủ công.
        </div>
      ) : (
        <div className="fallback-list">
          {queue.map((event) => {
            const imageUrl = resolvePlateImageUrl(event.image_url);
            const isBroken = Boolean(brokenImages[event.id]);
            const unverified = isUnverifiedPlate(event.detected_plate);
            const isBusy = busyEventId === event.id;
            const isConfirming = confirmOverrideId === event.id;
            const feedback = itemFeedback[event.id];

            return (
              <article key={event.id} className="fallback-card">
                <div className="fallback-media">
                  {imageUrl && !isBroken ? (
                    <a
                      href={imageUrl}
                      target="_blank"
                      rel="noreferrer"
                      className="camera-frame"
                      title="Mở ảnh chụp ESP32-CAM ở tab mới"
                    >
                      <img
                        src={imageUrl}
                        alt={`Ảnh chụp từ ESP32-CAM cho sự kiện #${event.id}`}
                        loading="lazy"
                        onError={() =>
                          setBrokenImages((prev) => ({ ...prev, [event.id]: true }))
                        }
                      />
                      <span className="camera-caption">Ảnh ESP32-CAM</span>
                    </a>
                  ) : (
                    <div className="camera-placeholder">
                      <span>Không có ảnh ESP32-CAM</span>
                    </div>
                  )}
                </div>

                <div className="fallback-body">
                  <div className="fallback-header">
                    <div className="fallback-badges">
                      <span className="event-id tabular">Sự kiện #{event.id}</span>
                      <span className="status-pill status-pill--neutral">
                        {DIRECTION_LABELS[event.direction]}
                      </span>
                      <span
                        className={`status-pill ${
                          event.action_taken === 'DENIED_MISMATCH'
                            ? 'status-pill--danger'
                            : 'status-pill--maintenance'
                        }`}
                      >
                        {ACTION_LABELS[event.action_taken]}
                      </span>
                    </div>
                    <time className="fallback-time tabular">
                      {formatDateTime(event.created_at)}
                    </time>
                  </div>

                  <dl className="fallback-facts">
                    <div>
                      <dt>Biển số nhận diện</dt>
                      <dd>
                        {unverified ? (
                          <span className="plate-tag plate-tag--unverified">
                            UNVERIFIED (biển số mờ)
                          </span>
                        ) : (
                          <span className="plate-tag tabular">{event.detected_plate}</span>
                        )}
                      </dd>
                    </div>
                    <div>
                      <dt>Thẻ RFID</dt>
                      <dd className="tabular">{event.rfid_uid ?? 'Không quẹt thẻ'}</dd>
                    </div>
                    <div>
                      <dt>Mã phiên gửi xe</dt>
                      <dd className="tabular">
                        {event.matched_session_id ?? 'Chưa gắn phiên'}
                      </dd>
                    </div>
                  </dl>

                  <div className="fallback-form">
                    <div className="field-row">
                      <label className="field" htmlFor={`plate-${event.id}`}>
                        <span>Sửa biển số thủ công</span>
                        <input
                          id={`plate-${event.id}`}
                          type="text"
                          className="input tabular"
                          placeholder="VD: 51A-123.45"
                          value={getPlateDraft(event)}
                          disabled={isBusy || !event.matched_session_id}
                          onChange={(e) =>
                            setPlateInputs((prev) => ({
                              ...prev,
                              [event.id]: e.target.value,
                            }))
                          }
                        />
                      </label>

                      <label className="field" htmlFor={`note-${event.id}`}>
                        <span>Ghi chú đối soát</span>
                        <input
                          id={`note-${event.id}`}
                          type="text"
                          className="input"
                          placeholder="VD: Đã đối chiếu trực tiếp tại cổng"
                          value={getNoteDraft(event.id)}
                          disabled={isBusy || !event.matched_session_id}
                          onChange={(e) =>
                            setNoteInputs((prev) => ({
                              ...prev,
                              [event.id]: e.target.value,
                            }))
                          }
                        />
                      </label>
                    </div>

                    <div className="fallback-actions">
                      <button
                        type="button"
                        className="btn btn--primary"
                        disabled={isBusy || !event.matched_session_id}
                        onClick={() => void handleSavePlate(event)}
                      >
                        {isBusy ? 'Đang xử lý...' : 'Lưu biển số'}
                      </button>

                      <button
                        type="button"
                        className="btn btn--ghost"
                        disabled={isBusy || !event.matched_session_id}
                        onClick={() => void handleAnnotateOnly(event)}
                      >
                        Lưu ghi chú
                      </button>

                      {!isConfirming ? (
                        <button
                          type="button"
                          className="btn btn--danger"
                          disabled={isBusy}
                          onClick={() => setConfirmOverrideId(event.id)}
                        >
                          Mở cổng (Override)
                        </button>
                      ) : null}
                    </div>

                    {isConfirming ? (
                      <div className="confirm-bar" role="alertdialog" aria-label="Xác nhận mở cổng ghi đè">
                        <p className="confirm-text">
                          Xác nhận ghi đè cảnh báo và mở thanh chắn cho sự kiện #{event.id}?
                        </p>
                        <div className="confirm-actions">
                          <button
                            type="button"
                            className="btn btn--danger"
                            disabled={isBusy}
                            onClick={() => void handleConfirmOverride(event)}
                          >
                            {isBusy ? 'Đang gửi lệnh...' : 'Xác nhận mở cổng'}
                          </button>
                          <button
                            type="button"
                            className="btn btn--ghost"
                            disabled={isBusy}
                            onClick={() => setConfirmOverrideId(null)}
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
                        <span>{feedback.text}</span>
                      </div>
                    ) : null}
                  </div>
                </div>
              </article>
            );
          })}
        </div>
      )}
    </section>
  );
}
