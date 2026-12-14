/**
 * Vercel Serverless Function — route `POST /api/gate-command` cho `apps/web-admin`.
 *
 * Tu chua hoan toan (khong import file `.ts` ngoai `api/` de tranh ERR_MODULE_NOT_FOUND
 * tren Node ESM runtime cua Vercel).
 *
 * Uu tien gui lenh truc tiep toi MQTT broker (`MQTT_URL` + `MQTT_USER` + `MQTT_PASS`)
 * theo topic `<MQTT_TOPIC_PREFIX>/gate/command` (QoS 1), va fallback proxy sang
 * `MCP_WORKER_URL` neu khong dat `MQTT_URL`.
 */

import crypto from 'node:crypto';
import mqtt from 'mqtt';

const GATE_ACTIONS = ['OPEN_SERVO', 'CLOSE_SERVO', 'OVERRIDE_ALLOW'] as const;
type GateAction = (typeof GATE_ACTIONS)[number];

const JSON_HEADERS = {
  'content-type': 'application/json; charset=utf-8',
  'cache-control': 'no-store',
};

function respond(status: number, body: Record<string, unknown>): Response {
  return new Response(JSON.stringify(body), { status, headers: JSON_HEADERS });
}

async function publishDirectMqtt(command: {
  command_id: string;
  action: GateAction;
  session_id: string | null;
  issued_by: string;
  ts: number;
}): Promise<void> {
  const mqttUrl = process.env.MQTT_URL?.trim();
  if (!mqttUrl) {
    throw new Error('Chưa cấu hình MQTT_URL trên máy chủ.');
  }
  const prefix = (process.env.MQTT_TOPIC_PREFIX?.trim() || 'spot-telemetry').replace(/\/+$/, '');
  const topic = `${prefix}/gate/command`;

  const client = mqtt.connect(mqttUrl, {
    clientId: `web-admin-${crypto.randomUUID().slice(0, 8)}`,
    username: process.env.MQTT_USER?.trim() || undefined,
    password: process.env.MQTT_PASS || undefined,
    clean: true,
    connectTimeout: 8_000,
    reconnectPeriod: 0,
  });

  await new Promise<void>((resolve, reject) => {
    const timer = setTimeout(() => {
      client.end(true);
      reject(new Error('Kết nối MQTT broker bị hết thời gian chờ (timeout).'));
    }, 9_000);
    client.once('connect', () => {
      clearTimeout(timer);
      resolve();
    });
    client.once('error', (err) => {
      clearTimeout(timer);
      client.end(true);
      reject(err);
    });
  });

  try {
    await new Promise<void>((resolve, reject) => {
      client.publish(topic, JSON.stringify(command), { qos: 1 }, (err) =>
        err ? reject(err) : resolve()
      );
    });
  } finally {
    await new Promise<void>((resolve) => client.end(false, {}, () => resolve()));
  }
}

export async function POST(request: Request): Promise<Response> {
  const raw = await request.text();
  if (!raw || !raw.trim()) {
    return respond(400, { accepted: false, reason: 'Thiếu dữ liệu yêu cầu điều khiển.' });
  }

  let parsed: Record<string, unknown>;
  try {
    const obj = JSON.parse(raw);
    if (typeof obj !== 'object' || obj === null || Array.isArray(obj)) {
      return respond(400, { accepted: false, reason: 'Dữ liệu phải là một đối tượng JSON.' });
    }
    parsed = obj as Record<string, unknown>;
  } catch {
    return respond(400, { accepted: false, reason: 'Dữ liệu không phải JSON hợp lệ.' });
  }

  const action = parsed['action'];
  if (typeof action !== 'string' || !GATE_ACTIONS.includes(action as GateAction)) {
    return respond(400, {
      accepted: false,
      reason: `Hành động không hợp lệ. Chỉ chấp nhận: ${GATE_ACTIONS.join(', ')}.`,
    });
  }

  const sessionId = typeof parsed['session_id'] === 'string' ? parsed['session_id'] : null;
  if (action === 'OVERRIDE_ALLOW' && !sessionId) {
    return respond(400, { accepted: false, reason: 'OVERRIDE_ALLOW bắt buộc có session_id.' });
  }

  const issuedBy =
    typeof parsed['issued_by'] === 'string' && parsed['issued_by'].trim()
      ? parsed['issued_by'].trim().slice(0, 128)
      : 'web-admin';

  const command = {
    command_id: crypto.randomUUID(),
    action: action as GateAction,
    session_id: sessionId,
    issued_by: issuedBy,
    ts: Math.floor(Date.now() / 1000),
  };

  // Duong 1 (uu tien): publish thang toi MQTT broker -> ESP32-S3 -> STM32H7 Servo
  if (process.env.MQTT_URL?.trim()) {
    try {
      await publishDirectMqtt(command);
      return respond(200, {
        accepted: true,
        reason: null,
        command_id: command.command_id,
        published_at: new Date().toISOString(),
      });
    } catch (err) {
      const detail = err instanceof Error ? err.message : String(err);
      return respond(502, {
        accepted: false,
        reason: `Không gửi được lệnh xuống MQTT broker: ${detail}`,
      });
    }
  }

  // Duong 2 (fallback): proxy sang Cloudflare MCP Worker
  const workerUrl = process.env.MCP_WORKER_URL?.trim();
  const adminToken = process.env.ADMIN_TOKEN?.trim();
  if (!workerUrl) {
    return respond(502, {
      accepted: false,
      reason: 'Chưa cấu hình MQTT_URL hoặc MCP_WORKER_URL trên máy chủ.',
    });
  }

  try {
    const endpoint = `${workerUrl.replace(/\/+$/, '')}/mcp`;
    const headers: Record<string, string> = { 'content-type': 'application/json' };
    if (adminToken) headers['authorization'] = `Bearer ${adminToken}`;

    const res = await fetch(endpoint, {
      method: 'POST',
      headers,
      body: JSON.stringify({
        jsonrpc: '2.0',
        id: `gate-cmd-${Date.now()}`,
        method: 'tools/call',
        params: {
          name: 'control_gate_servo',
          arguments: {
            action: command.action,
            session_id: command.session_id,
            issued_by: command.issued_by,
          },
        },
      }),
    });

    const rpc = (await res.json().catch(() => null)) as {
      result?: { structuredContent?: Record<string, unknown> };
      error?: { message?: string };
    } | null;

    if (!res.ok || rpc?.error?.message) {
      return respond(502, {
        accepted: false,
        reason: rpc?.error?.message ?? `MCP Worker trả về lỗi HTTP ${res.status}.`,
      });
    }

    const structured = rpc?.result?.structuredContent;
    if (!structured || typeof structured['accepted'] !== 'boolean') {
      return respond(502, {
        accepted: false,
        reason: 'MCP Worker trả về phản hồi không đúng định dạng.',
      });
    }

    return respond(structured['accepted'] ? 200 : 502, structured);
  } catch (err) {
    const detail = err instanceof Error ? err.message : String(err);
    return respond(502, {
      accepted: false,
      reason: `Không kết nối được MCP Worker: ${detail}`,
    });
  }
}

export async function GET(): Promise<Response> {
  return respond(405, { accepted: false, reason: 'Chỉ chấp nhận phương thức POST.' });
}
