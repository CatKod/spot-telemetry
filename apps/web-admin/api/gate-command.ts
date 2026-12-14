/**
 * Vercel Serverless Function — route `POST /api/gate-command` cho `apps/web-admin`.
 *
 * Dung chung core logic `handleGateCommand` voi Cloudflare Pages Function va Vite dev middleware.
 * Bien moi truong (dat tren Vercel Dashboard, server-side):
 *   MCP_WORKER_URL  — vd: https://spot-telemetry-mcp.<subdomain>.workers.dev
 *   ADMIN_TOKEN     — token chung voi MCP Worker
 */

import { handleGateCommand } from '../src/server/gate-command.ts';

export async function POST(request: Request): Promise<Response> {
  const raw = await request.text();
  const result = await handleGateCommand('POST', raw, {
    mcpWorkerUrl: process.env.MCP_WORKER_URL,
    adminToken: process.env.ADMIN_TOKEN,
  });

  return new Response(JSON.stringify(result.body), {
    status: result.status,
    headers: { 'content-type': 'application/json', 'cache-control': 'no-store' },
  });
}

export async function GET(): Promise<Response> {
  return new Response(JSON.stringify({ accepted: false, reason: 'Chi chap nhan POST.' }), {
    status: 405,
    headers: { 'content-type': 'application/json', 'cache-control': 'no-store' },
  });
}
