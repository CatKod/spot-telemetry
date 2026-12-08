import { test } from 'node:test';
import assert from 'node:assert/strict';
import {
  parseGateCommand,
  callMcpWorker,
  handleGateCommand,
  type GateCommandDeps,
} from '../src/server/gate-command.ts';

const MCP_URL = 'https://mcp.example.workers.dev';

function jsonResponse(body: unknown, status = 200): Response {
  return new Response(JSON.stringify(body), {
    status,
    headers: { 'content-type': 'application/json' },
  });
}

test('parseGateCommand: chap nhan 3 action hop le', () => {
  const cases: Array<[string, Record<string, unknown>]> = [
    ['OPEN_SERVO', { action: 'OPEN_SERVO' }],
    ['CLOSE_SERVO', { action: 'CLOSE_SERVO' }],
    ['OVERRIDE_ALLOW', { action: 'OVERRIDE_ALLOW', session_id: 'sess-1' }],
  ];
  for (const [action, payload] of cases) {
    const result = parseGateCommand(JSON.stringify(payload));
    assert.equal(result.ok, true);
    if (result.ok) assert.equal(result.command.action, action);
  }
});

test('parseGateCommand: tu choi action la / body hong / rong', () => {
  assert.equal(parseGateCommand(null).ok, false);
  assert.equal(parseGateCommand('').ok, false);
  assert.equal(parseGateCommand('not json').ok, false);
  assert.equal(parseGateCommand('[]').ok, false);
  assert.equal(parseGateCommand(JSON.stringify({ action: 'DROP_TABLE' })).ok, false);
  assert.equal(parseGateCommand(JSON.stringify({})).ok, false);
});

test('parseGateCommand: OVERRIDE_ALLOW yeu cau session_id', () => {
  const result = parseGateCommand(JSON.stringify({ action: 'OVERRIDE_ALLOW' }));
  assert.equal(result.ok, false);
  if (!result.ok) assert.match(result.error, /session_id/);

  const ok = parseGateCommand(
    JSON.stringify({ action: 'OVERRIDE_ALLOW', session_id: 'sess-1' })
  );
  assert.equal(ok.ok, true);
});

test('parseGateCommand: cat session_id / issued_by toi da 128 ky tu', () => {
  const result = parseGateCommand(
    JSON.stringify({ action: 'OPEN_SERVO', issued_by: 'x'.repeat(300) })
  );
  assert.equal(result.ok, true);
  if (result.ok) assert.equal(result.command.issued_by?.length, 128);
});

test('callMcpWorker: thieu config -> rejected, khong goi network', async () => {
  let called = false;
  const fetchImpl = (async () => {
    called = true;
    return jsonResponse({});
  }) as unknown as typeof fetch;

  const result = await callMcpWorker(
    { action: 'OPEN_SERVO' },
    { fetchImpl }
  );
  assert.equal(result.accepted, false);
  assert.equal(called, false);
  assert.match(result.reason ?? '', /MCP_WORKER_URL/);
});

test('callMcpWorker: gui dung JSON-RPC control_gate_servo', async () => {
  let capturedUrl = '';
  let capturedInit: RequestInit | undefined;

  const fetchImpl = (async (url: string | URL | Request, init?: RequestInit) => {
    capturedUrl = String(url);
    capturedInit = init;
    return jsonResponse({
      jsonrpc: '2.0',
      id: 'x',
      result: {
        structuredContent: {
          accepted: true,
          reason: null,
          command_id: 'cmd-1',
          published_at: '2026-12-08T00:00:00.000Z',
        },
      },
    });
  }) as unknown as typeof fetch;

  const result = await callMcpWorker(
    { action: 'OVERRIDE_ALLOW', session_id: 'sess-9', issued_by: 'admin' },
    { mcpWorkerUrl: MCP_URL, adminToken: 'tok', fetchImpl }
  );

  assert.equal(result.accepted, true);
  assert.equal(result.command_id, 'cmd-1');
  assert.equal(capturedUrl, `${MCP_URL}/mcp`);
  assert.equal(
    (capturedInit?.headers as Record<string, string>)['authorization'],
    'Bearer tok'
  );

  const body = JSON.parse(String(capturedInit?.body)) as {
    method: string;
    params: { name: string; arguments: Record<string, unknown> };
  };
  assert.equal(body.method, 'tools/call');
  assert.equal(body.params.name, 'control_gate_servo');
  assert.equal(body.params.arguments['action'], 'OVERRIDE_ALLOW');
  assert.equal(body.params.arguments['session_id'], 'sess-9');
});

test('callMcpWorker: MCP Worker tu choi -> accepted=false, giu ly do', async () => {
  const fetchImpl = (async () =>
    jsonResponse({
      jsonrpc: '2.0',
      id: 'x',
      result: {
        structuredContent: {
          accepted: false,
          reason: 'Khong co quyen Admin de dieu khien cong.',
        },
      },
    })) as unknown as typeof fetch;

  const result = await callMcpWorker(
    { action: 'OPEN_SERVO' },
    { mcpWorkerUrl: MCP_URL, adminToken: 'tok', fetchImpl }
  );
  assert.equal(result.accepted, false);
  assert.match(result.reason ?? '', /quyen Admin/);
});

test('callMcpWorker: loi network -> rejected, khong nem exception', async () => {
  const fetchImpl = (async () => {
    throw new Error('ECONNREFUSED');
  }) as unknown as typeof fetch;

  const result = await callMcpWorker(
    { action: 'OPEN_SERVO' },
    { mcpWorkerUrl: MCP_URL, adminToken: 'tok', fetchImpl }
  );
  assert.equal(result.accepted, false);
  assert.match(result.reason ?? '', /ECONNREFUSED/);
});

test('callMcpWorker: response khong dung contract -> rejected', async () => {
  const fetchImpl = (async () =>
    jsonResponse({ jsonrpc: '2.0', id: 'x', result: {} })) as unknown as typeof fetch;

  const result = await callMcpWorker(
    { action: 'OPEN_SERVO' },
    { mcpWorkerUrl: MCP_URL, adminToken: 'tok', fetchImpl }
  );
  assert.equal(result.accepted, false);
  assert.match(result.reason ?? '', /contract/);
});

test('handleGateCommand: method khong phai POST -> 405', async () => {
  const deps: GateCommandDeps = {};
  const result = await handleGateCommand('GET', null, deps);
  assert.equal(result.status, 405);
});

test('handleGateCommand: body hong -> 400', async () => {
  const result = await handleGateCommand('POST', '{bad json', {});
  assert.equal(result.status, 400);
  assert.equal(result.body.accepted, false);
});

test('handleGateCommand: lenh hop le -> 200 khi MCP Worker chap nhan', async () => {
  const fetchImpl = (async () =>
    jsonResponse({
      jsonrpc: '2.0',
      id: 'x',
      result: {
        structuredContent: { accepted: true, reason: null, command_id: 'cmd-7' },
      },
    })) as unknown as typeof fetch;

  const result = await handleGateCommand(
    'POST',
    JSON.stringify({ action: 'OPEN_SERVO', issued_by: 'web-admin' }),
    { mcpWorkerUrl: MCP_URL, adminToken: 'tok', fetchImpl }
  );

  assert.equal(result.status, 200);
  assert.equal(result.body.accepted, true);
  assert.equal(result.body.command_id, 'cmd-7');
});

test('handleGateCommand: MCP Worker tu choi -> 502', async () => {
  const fetchImpl = (async () =>
    jsonResponse({
      jsonrpc: '2.0',
      id: 'x',
      result: { structuredContent: { accepted: false, reason: 'Tu choi' } },
    })) as unknown as typeof fetch;

  const result = await handleGateCommand('POST', JSON.stringify({ action: 'CLOSE_SERVO' }), {
    mcpWorkerUrl: MCP_URL,
    adminToken: 'tok',
    fetchImpl,
  });

  assert.equal(result.status, 502);
  assert.equal(result.body.accepted, false);
  assert.equal(result.body.reason, 'Tu choi');
});
