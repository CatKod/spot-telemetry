/**
 * Core handler cua API route `/api/gate-command` cho `apps/web-admin`.
 *
 * **Vi tri trien khai:**
 * 1. Cloudflare Pages Function: `functions/api/gate-command.ts`
 * 2. Vite dev middleware: `vite.config.ts` (dev local)
 *
 * Ca hai deu goi `handleGateCommand` o day -> mot noi duy nhat chua logic.
 *
 * **Ly do proxy qua MCP Worker thay vi publish MQTT truc tiep:**
 * `services/mcp-worker` da co san `control_gate_servo` — da kiem tra
 * `ADMIN_TOKEN`, da rang buoc `session_id` cho `OVERRIDE_ALLOW`, da sinh
 * `command_id` UUID va da publish dung `{prefix}/gate/command` theo contract.
 * Proxy de tai su dung, khong nhanh ban phai viet lai.
 *
 * Bien moi truong (server-side, KHONG expose ra trinh duyet):
 *   MCP_WORKER_URL  — vd: https://spot-telemetry-mcp.<subdomain>.workers.dev
 *   ADMIN_TOKEN     — token chung voi MCP Worker
 */

export type GateAction = 'OPEN_SERVO' | 'CLOSE_SERVO' | 'OVERRIDE_ALLOW';

export const GATE_ACTIONS: readonly GateAction[] = [
  'OPEN_SERVO',
  'CLOSE_SERVO',
  'OVERRIDE_ALLOW',
];

export interface GateCommandRequest {
  action: GateAction;
  session_id?: string | null;
  issued_by?: string;
}

export interface GateCommandResponse {
  accepted: boolean;
  reason: string | null;
  command_id?: string;
  published_at?: string;
}

export interface GateCommandDeps {
  /** URL cua MCP Worker. Khong co gia tri -> handler tra loi "chua cau hinh". */
  mcpWorkerUrl?: string;
  /** Token Admin gui len MCP Worker qua header `Authorization: Bearer`. */
  adminToken?: string;
  /** Inject `fetch` de test khong can network that. */
  fetchImpl?: typeof fetch;
}

/** Body raw cua request (da doc san). */
export type RawBody = string | null;

const MAX_BODY_BYTES = 8 * 1024;

/**
 * Parse va kiem tra body lenh.
 *
 * @returns `{ ok: true, command }` hoac `{ ok: false, error }`.
 */
export function parseGateCommand(
  raw: RawBody
): { ok: true; command: GateCommandRequest } | { ok: false; error: string } {
  if (!raw || raw.trim() === '') {
    return { ok: false, error: 'Body rong — thieu hanh dong can thuc hien.' };
  }
  if (raw.length > MAX_BODY_BYTES) {
    return { ok: false, error: 'Body qua lon.' };
  }

  let parsed: unknown;
  try {
    parsed = JSON.parse(raw);
  } catch {
    return { ok: false, error: 'Body khong phai JSON hop le.' };
  }

  if (typeof parsed !== 'object' || parsed === null || Array.isArray(parsed)) {
    return { ok: false, error: 'Body phai la mot JSON object.' };
  }

  const body = parsed as Record<string, unknown>;
  const action = body['action'];

  if (typeof action !== 'string' || !GATE_ACTIONS.includes(action as GateAction)) {
    return {
      ok: false,
      error: `Hanh dong khong hop le. Chi chap nhan: ${GATE_ACTIONS.join(', ')}.`,
    };
  }

  const sessionId = body['session_id'];
  if (sessionId !== undefined && sessionId !== null && typeof sessionId !== 'string') {
    return { ok: false, error: 'session_id phai la chuoi.' };
  }

  const issuedBy = body['issued_by'];
  if (issuedBy !== undefined && typeof issuedBy !== 'string') {
    return { ok: false, error: 'issued_by phai la chuoi.' };
  }

  const command: GateCommandRequest = {
    action: action as GateAction,
    session_id: typeof sessionId === 'string' ? sessionId : null,
    issued_by: typeof issuedBy === 'string' ? issuedBy.slice(0, 128) : undefined,
  };

  // OVERRIDE_ALLOW phai tro toi mot phien cu the — cho phep kiem tra o server
  // truoc khi gui di, dung chung quy tac voi MCP Worker.
  if (command.action === 'OVERRIDE_ALLOW' && !command.session_id) {
    return { ok: false, error: 'OVERRIDE_ALLOW bat buoc co session_id.' };
  }

  return { ok: true, command };
}

/**
 * Goi `control_gate_servo` cua MCP Worker qua JSON-RPC 2.0 (Streamable HTTP).
 */
export async function callMcpWorker(
  command: GateCommandRequest,
  deps: GateCommandDeps
): Promise<GateCommandResponse> {
  const workerUrl = deps.mcpWorkerUrl?.trim();
  if (!workerUrl) {
    return { accepted: false, reason: 'Chua cau hinh MCP_WORKER_URL tren server.' };
  }
  if (!deps.adminToken?.trim()) {
    return { accepted: false, reason: 'Chua cau hinh ADMIN_TOKEN tren server.' };
  }

  const doFetch = deps.fetchImpl ?? fetch;
  const endpoint = `${workerUrl.replace(/\/+$/, '')}/mcp`;

  const payload = {
    jsonrpc: '2.0',
    id: `gate-cmd-${Date.now()}`,
    method: 'tools/call',
    params: {
      name: 'control_gate_servo',
      arguments: {
        action: command.action,
        session_id: command.session_id ?? null,
        issued_by: command.issued_by ?? 'web-admin',
      },
    },
  };

  let response: Response;
  try {
    response = await doFetch(endpoint, {
      method: 'POST',
      headers: {
        'content-type': 'application/json',
        authorization: `Bearer ${deps.adminToken}`,
      },
      body: JSON.stringify(payload),
    });
  } catch (err) {
    const message = err instanceof Error ? err.message : String(err);
    return { accepted: false, reason: `Khong ket noi duoc MCP Worker: ${message}` };
  }

  let body: unknown;
  try {
    body = await response.json();
  } catch {
    return {
      accepted: false,
      reason: `MCP Worker tra ve phan hoi khong phai JSON (HTTP ${response.status}).`,
    };
  }

  if (!response.ok) {
    return {
      accepted: false,
      reason: `MCP Worker tra ve HTTP ${response.status}.`,
    };
  }

  const rpc = body as {
    result?: { structuredContent?: GateCommandResponse };
    error?: { message?: string };
  };

  if (rpc.error?.message) {
    return { accepted: false, reason: rpc.error.message };
  }

  const structured = rpc.result?.structuredContent;
  if (!structured || typeof structured.accepted !== 'boolean') {
    return {
      accepted: false,
      reason: 'MCP Worker tra ve ket qua khong dung contract control_gate_servo.',
    };
  }

  return {
    accepted: structured.accepted,
    reason: structured.reason ?? null,
    command_id: structured.command_id,
    published_at: structured.published_at,
  };
}

/**
 * Handler chinh cua route `/api/gate-command`.
 *
 * @param method  HTTP method cua request.
 * @param raw     Body da doc san (string) hoac null.
 */
export async function handleGateCommand(
  method: string,
  raw: RawBody,
  deps: GateCommandDeps
): Promise<{ status: number; body: GateCommandResponse & { error?: string } }> {
  if (method.toUpperCase() !== 'POST') {
    return {
      status: 405,
      body: { accepted: false, reason: 'Chi chap nhan POST.', error: 'Method not allowed' },
    };
  }

  const parsed = parseGateCommand(raw);
  if (!parsed.ok) {
    return {
      status: 400,
      body: { accepted: false, reason: parsed.error, error: parsed.error },
    };
  }

  const result = await callMcpWorker(parsed.command, deps);
  return {
    status: result.accepted ? 200 : 502,
    body: result,
  };
}
