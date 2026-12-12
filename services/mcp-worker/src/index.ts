/**
 * Cloudflare Worker — MCP Server cho `spot-telemetry`.
 *
 * Worker nay expose MCP qua HTTP (Streamable HTTP transport). Khong can Durable
 * Object: 5 tool deu stateless, chi doc/ghi Supabase + publish MQTT.
 *
 * Bien moi truong (wrangler secret / vars):
 *   SUPABASE_URL, SUPABASE_SERVICE_ROLE_KEY
 *   MQTT_URL (vd: mqtts://broker.emqx.io:8883)
 *   MQTT_TOPIC_PREFIX (mac dinh spot-telemetry)
 *   ADMIN_TOKEN (token cho control_gate_servo; bo trong = dev mode)
 */

import { createServerClient } from '@spot-telemetry/supabase-client';
import { TOOLS, getTool, listToolsPayload, type ToolContext } from './tools.ts';

export interface Env {
  SUPABASE_URL: string;
  SUPABASE_SERVICE_ROLE_KEY: string;
  MQTT_URL?: string;
  MQTT_USER?: string;
  MQTT_PASS?: string;
  MQTT_TOPIC_PREFIX?: string;
  ADMIN_TOKEN?: string;
}

interface JsonRpcRequest {
  jsonrpc?: string;
  id?: string | number | null;
  method?: string;
  params?: Record<string, unknown>;
}

interface JsonRpcResponse {
  jsonrpc: '2.0';
  id: string | number | null;
  result?: unknown;
  error?: { code: number; message: string };
}

const PROTOCOL_VERSION = '2025-06-18';

const LOGO_SVG = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" fill="none"><defs><linearGradient id="st-bg" x1="6" y1="4" x2="58" y2="60" gradientUnits="userSpaceOnUse"><stop offset="0%" stop-color="#0F766E"/><stop offset="100%" stop-color="#0B1220"/></linearGradient><linearGradient id="st-arc" x1="36" y1="12" x2="54" y2="30" gradientUnits="userSpaceOnUse"><stop offset="0%" stop-color="#5EEAD4"/><stop offset="100%" stop-color="#2DD4BF"/></linearGradient></defs><rect x="2" y="2" width="60" height="60" rx="15" fill="url(#st-bg)"/><rect x="2.75" y="2.75" width="58.5" height="58.5" rx="14.25" stroke="#2DD4BF" stroke-opacity="0.28" stroke-width="1.5"/><path d="M19 47V17H32.5C38.85 17 43.5 21.15 43.5 27C43.5 32.85 38.85 37 32.5 37H25.5V47H19ZM25.5 31.2H32C34.95 31.2 37 29.45 37 27C37 24.55 34.95 22.8 32 22.8H25.5V31.2Z" fill="#FFFFFF"/><path d="M44.5 14.5C47.8 16.3 50.2 19.3 51.2 23" stroke="url(#st-arc)" stroke-width="2.8" stroke-linecap="round"/><path d="M42.8 19.2C44.8 20.3 46.2 22.1 46.8 24.3" stroke="url(#st-arc)" stroke-width="2.6" stroke-linecap="round"/><circle cx="43" cy="44" r="3.5" fill="#2DD4BF"/></svg>`;

/** Tu build MQTT client lai theo request — Worker isolate nen khong giu state. */
async function publishCommand(
  env: Env,
  command: {
    command_id: string;
    action: 'OPEN_SERVO' | 'CLOSE_SERVO' | 'OVERRIDE_ALLOW';
    session_id?: string | null;
    issued_by?: string;
    ts?: number;
  }
): Promise<void> {
  if (!env.MQTT_URL) {
    throw new Error('Chua cau hinh MQTT_URL — khong gui duoc lenh xuong firmware.');
  }

  const { default: mqtt } = await import('mqtt');
  const prefix = env.MQTT_TOPIC_PREFIX ?? 'spot-telemetry';

  const client = mqtt.connect(env.MQTT_URL, {
    clientId: `mcp-worker-${crypto.randomUUID().slice(0, 8)}`,
    username: env.MQTT_USER || undefined,
    password: env.MQTT_PASS || undefined,
    clean: true,
    connectTimeout: 10_000,
  });

  await new Promise<void>((resolve, reject) => {
    const timer = setTimeout(() => reject(new Error('MQTT connect timeout')), 12_000);
    client.once('connect', () => {
      clearTimeout(timer);
      resolve();
    });
    client.once('error', (err) => {
      clearTimeout(timer);
      reject(err);
    });
  });

  try {
    await new Promise<void>((resolve, reject) => {
      client.publish(
        `${prefix}/gate/command`,
        JSON.stringify(command),
        { qos: 1 },
        (err) => (err ? reject(err) : resolve())
      );
    });
  } finally {
    await new Promise<void>((resolve) => client.end(false, {}, () => resolve()));
  }
}

const CORS_HEADERS: Record<string, string> = {
  'access-control-allow-origin': '*',
  'access-control-allow-headers':
    'content-type, authorization, mcp-session-id, mcp-protocol-version',
  'access-control-allow-methods': 'GET, POST, DELETE, OPTIONS',
};

function jsonResponse(body: unknown, status = 200): Response {
  return new Response(JSON.stringify(body), {
    status,
    headers: {
      'content-type': 'application/json',
      ...CORS_HEADERS,
    },
  });
}

function rpcResult(id: string | number | null | undefined, result: unknown): JsonRpcResponse {
  return { jsonrpc: '2.0', id: id ?? null, result };
}

function rpcError(
  id: string | number | null | undefined,
  code: number,
  message: string
): JsonRpcResponse {
  return { jsonrpc: '2.0', id: id ?? null, error: { code, message } };
}

async function handleToolCall(
  env: Env,
  params: Record<string, unknown>,
  callerToken: string | undefined
): Promise<unknown> {
  const name = params['name'];
  if (typeof name !== 'string') {
    throw new Error('Thieu ten tool.');
  }
  const tool = getTool(name);
  if (!tool) {
    throw new Error(`Khong tim thay tool: ${name}`);
  }

  const args = (params['arguments'] ?? {}) as Record<string, unknown>;

  const ctx: ToolContext = {
    client: createServerClient({
      url: env.SUPABASE_URL,
      key: env.SUPABASE_SERVICE_ROLE_KEY,
    }),
    publisher: {
      publish: (command) => publishCommand(env, command),
    },
    adminToken: env.ADMIN_TOKEN,
    callerToken,
  };

  const output = await tool.handler(args, ctx);

  return {
    content: [{ type: 'text', text: JSON.stringify(output, null, 2) }],
    structuredContent: output,
  };
}

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    if (request.method === 'OPTIONS') {
      return new Response(null, { status: 204, headers: CORS_HEADERS });
    }

    const url = new URL(request.url);
    const logoUrl = `${url.origin}/logo.svg`;

    // Logo & favicon.
    if (
      request.method === 'GET' &&
      (url.pathname === '/logo.svg' ||
        url.pathname === '/favicon.svg' ||
        url.pathname === '/favicon.ico')
    ) {
      return new Response(LOGO_SVG, {
        status: 200,
        headers: {
          'content-type': 'image/svg+xml; charset=utf-8',
          'cache-control': 'public, max-age=86400',
          ...CORS_HEADERS,
        },
      });
    }

    // Health check.
    if (url.pathname === '/health') {
      return jsonResponse({ status: 'ok', logo: logoUrl, tools: TOOLS.map((t) => t.name) });
    }

    // Stateless session close (MCP Streamable HTTP spec).
    if (request.method === 'DELETE' && (url.pathname === '/mcp' || url.pathname === '/')) {
      return new Response(null, { status: 204, headers: CORS_HEADERS });
    }

    // GET /mcp: Streamable HTTP client xin SSE -> tra 405 (stateless POST-only);
    // trinh duyet / curl kiem tra nhanh -> tra danh sach tool.
    if (request.method === 'GET' && (url.pathname === '/mcp' || url.pathname === '/')) {
      const accept = request.headers.get('accept') ?? '';
      if (accept.includes('text/event-stream')) {
        return new Response(null, { status: 405, headers: { ...CORS_HEADERS, allow: 'POST, OPTIONS, DELETE' } });
      }
      return jsonResponse(listToolsPayload());
    }

    if (request.method !== 'POST') {
      return jsonResponse({ error: 'Method not allowed' }, 405);
    }

    let payload: JsonRpcRequest | JsonRpcRequest[];
    try {
      payload = (await request.json()) as JsonRpcRequest | JsonRpcRequest[];
    } catch {
      return jsonResponse(rpcError(null, -32700, 'Parse error'), 400);
    }

    const authHeader = request.headers.get('authorization') ?? '';
    const callerToken = authHeader.startsWith('Bearer ')
      ? authHeader.slice('Bearer '.length).trim()
      : undefined;

    const requests = Array.isArray(payload) ? payload : [payload];

    const responses: JsonRpcResponse[] = [];
    for (const req of requests) {
      const method = req.method;

      if (method === 'initialize') {
        responses.push(
          rpcResult(req.id, {
            protocolVersion: PROTOCOL_VERSION,
            capabilities: { tools: { listChanged: false } },
            serverInfo: {
              name: 'spot-telemetry-mcp',
              title: 'Spot Telemetry MCP',
              version: '0.1.0',
              icons: [{ src: logoUrl, mimeType: 'image/svg+xml' }],
            },
          })
        );
      } else if (
        (typeof method === 'string' && method.startsWith('notifications/')) ||
        req.id === undefined
      ) {
        // JSON-RPC notification — khong tra response.
      } else if (method === 'tools/list') {
        responses.push(rpcResult(req.id, listToolsPayload()));
      } else if (method === 'tools/call') {
        try {
          const result = await handleToolCall(env, req.params ?? {}, callerToken);
          responses.push(rpcResult(req.id, result));
        } catch (err) {
          const message = err instanceof Error ? err.message : String(err);
          responses.push(
            rpcResult(req.id, {
              content: [{ type: 'text', text: `Loi thuc thi tool: ${message}` }],
              isError: true,
            })
          );
        }
      } else if (method === 'ping') {
        responses.push(rpcResult(req.id, {}));
      } else {
        responses.push(rpcError(req.id, -32601, `Method khong ho tro: ${method}`));
      }
    }

    if (responses.length === 0) {
      return new Response(null, { status: 202, headers: CORS_HEADERS });
    }
    return jsonResponse(Array.isArray(payload) ? responses : responses[0]);
  },
};
