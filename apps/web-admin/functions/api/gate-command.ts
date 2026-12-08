/**
 * Cloudflare Pages Function — route `/api/gate-command`.
 *
 * Duong dan file Pages Function quyet dinh URL:
 *   functions/api/gate-command.ts  ->  POST /api/gate-command
 *
 * Ham xu ly dung chung voi Vite dev middleware (`src/server/gate-command.ts`).
 *
 * Bien moi truong (dat trong Cloudflare Pages dashboard, KHONG commit):
 *   MCP_WORKER_URL  — vd: https://spot-telemetry-mcp.<subdomain>.workers.dev
 *   ADMIN_TOKEN     — token chung voi MCP Worker
 */

import { handleGateCommand } from '../../src/server/gate-command.ts';

export interface GateCommandEnv {
  MCP_WORKER_URL?: string;
  ADMIN_TOKEN?: string;
}

/**
 * Pages Function se tu dong gan `onRequest` — handler nay nhan `Request` va
 * tra ve `Response`, dung chuan cua Cloudflare Pages Functions.
 */
export async function onRequest(request: Request, env: GateCommandEnv): Promise<Response> {
  if (request.method !== 'POST') {
    return new Response(JSON.stringify({ accepted: false, reason: 'Chi chap nhan POST.' }), {
      status: 405,
      headers: { 'content-type': 'application/json', 'cache-control': 'no-store' },
    });
  }

  const raw = await request.text();
  const result = await handleGateCommand('POST', raw, {
    mcpWorkerUrl: env.MCP_WORKER_URL,
    adminToken: env.ADMIN_TOKEN,
  });

  return new Response(JSON.stringify(result.body), {
    status: result.status,
    headers: { 'content-type': 'application/json', 'cache-control': 'no-store' },
  });
}
