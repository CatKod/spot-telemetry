import type { DeviceNodeId, DeviceStatus } from '@spot-telemetry/shared-types';
import { deviceLabel } from '../lib/data.ts';

export interface DeviceHealthProps {
  devices: DeviceStatus[];
}

const EXPECTED_NODES: readonly DeviceNodeId[] = [
  'esp32-s3',
  'stm32h7',
  'esp32-cam',
  'esp32-p4',
];

function formatUptime(seconds: number): string {
  if (!Number.isFinite(seconds) || seconds <= 0) {
    return '0 giây';
  }
  const days = Math.floor(seconds / 86400);
  const hours = Math.floor((seconds % 86400) / 3600);
  const minutes = Math.floor((seconds % 3600) / 60);
  const secs = Math.floor(seconds % 60);

  if (days > 0) {
    return `${days} ngày ${hours} giờ`;
  }
  if (hours > 0) {
    return `${hours} giờ ${minutes} phút`;
  }
  if (minutes > 0) {
    return `${minutes} phút ${secs} giây`;
  }
  return `${secs} giây`;
}

function formatLastSeen(iso: string | null): string {
  if (!iso) {
    return 'Chưa có dữ liệu';
  }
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

export function DeviceHealth({ devices }: DeviceHealthProps) {
  const byId = new Map<DeviceNodeId, DeviceStatus>(
    devices.map((item) => [item.device_id, item]),
  );

  const normalizedDevices = EXPECTED_NODES.map((nodeId) => {
    const found = byId.get(nodeId);
    if (found) {
      return {
        nodeId,
        status: found,
      };
    }
    return {
      nodeId,
      status: null,
    };
  });

  const onlineCount = normalizedDevices.filter((item) => item.status?.is_online).length;

  return (
    <section className="panel panel--devices" aria-labelledby="devices-heading">
      <div className="panel-head">
        <div>
          <h2 id="devices-heading" className="panel-title">
            Sức khỏe thiết bị (4 MCU)
          </h2>
          <p className="panel-subtitle">
            Tín hiệu heartbeat và cường độ kết nối của các bo mạch tại bãi.
          </p>
        </div>
        <span
          className={`status-pill tabular ${
            onlineCount === EXPECTED_NODES.length
              ? 'status-pill--free'
              : 'status-pill--danger'
          }`}
        >
          {onlineCount}/{EXPECTED_NODES.length} trực tuyến
        </span>
      </div>

      <div className="device-list">
        {normalizedDevices.map(({ nodeId, status }) => {
          const isOnline = Boolean(status?.is_online);
          const rssiText =
            status && status.rssi !== null ? `${status.rssi} dBm` : '—';
          const uptimeText = status ? formatUptime(status.uptime_sec) : '—';
          const lastSeenText = status ? formatLastSeen(status.last_seen) : 'Chưa báo danh';

          return (
            <article
              key={nodeId}
              className={`device-item ${isOnline ? 'device-item--online' : 'device-item--offline'}`}
            >
              <div className="device-top">
                <div className="device-identity">
                  <strong className="device-name">{deviceLabel(nodeId)}</strong>
                  <span className="device-code tabular">{nodeId}</span>
                </div>
                <span
                  className={`status-pill ${
                    isOnline ? 'status-pill--free' : 'status-pill--danger'
                  }`}
                >
                  {isOnline ? 'Trực tuyến' : 'Mất kết nối'}
                </span>
              </div>

              <dl className="device-metrics">
                <div>
                  <dt>Tín hiệu (RSSI)</dt>
                  <dd className="tabular">{rssiText}</dd>
                </div>
                <div>
                  <dt>Thời gian chạy</dt>
                  <dd className="tabular">{uptimeText}</dd>
                </div>
                <div>
                  <dt>Lần cuối</dt>
                  <dd className="tabular">{lastSeenText}</dd>
                </div>
              </dl>

              {!isOnline ? (
                <div className="device-error" role="alert">
                  {status?.last_error
                    ? `Lỗi gần nhất: ${status.last_error}`
                    : 'Chưa nhận được tín hiệu heartbeat gần đây.'}
                </div>
              ) : status?.last_error ? (
                <div className="device-warning">
                  Cảnh báo gần nhất: {status.last_error}
                </div>
              ) : null}
            </article>
          );
        })}
      </div>
    </section>
  );
}
