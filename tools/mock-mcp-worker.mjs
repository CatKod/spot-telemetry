/**
 * Mock MCP Worker — dung cho kiem chung end-to-end route `/api/gate-command`.
 *
 * Chay: node tools/mock-mcp-worker.mjs [port]
 * Tra ve ket qua `control_gate_servo` giong het MCP Worker that:
 *   - 401 neu thieu / sai ADMIN_TOKEN
 *   - 400 neu thieu session_id cho OVERRIDE_ALLOW
 *   - 200 accepted cho lenh hop le
 */

import { createServer } from 'node:http';

const port = Number(process.argv[2] ?? 8787);
const adminToken = process.env['ADMIN_TOKEN'] ?? 'test-admin-token';

const server = createServer((req, res) => {
  const send = (status, body) => {
    res.writeHead(status, { 'content-type': 'application/json' });
    res.end(JSON.stringify(body));
  };

  const { pathname } = new URL(req.url ?? '/', `http://${req.headers.host ?? 'localhost'}`);

  if (req.method === 'GET' && pathname === '/health') {
    send(200, { status: 'ok', mock: true });
    return;
  }

  let raw = '';
  req.on('data', (c) => (raw += c));
  req.on('end', () => {
    let payload;
    try {
      payload = JSON.parse(raw);
    } catch {
      send(400, { jsonrpc: '2.0', id: null, error: { code: -32700, message: 'Parse error' } });
      return;
    }

    if (payload.method !== 'tools/call' || payload.params?.name !== 'control_gate_servo') {
      send(200, {
        jsonrpc: '2.0',
        id: payload.id ?? null,
        error: { code: -32601, message: 'Method khong ho tro' },
      });
      return;
    }

    const auth = req.headers.authorization ?? '';
    if (!auth.startsWith('Bearer ') || auth.slice('Bearer '.length).trim() !== adminToken) {
      send(200, {
        jsonrpc: '2.0',
        id: payload.id ?? null,
        result: {
          content: [{ type: 'text', text: 'Khong co quyen Admin de dieu khien cong.' }],
          structuredContent: {
            accepted: false,
            reason: 'Khong co quyen Admin de dieu khien cong.',
          },
          isError: true,
        },
      });
      return;
    }

    const args = payload.params.arguments ?? {};
    if (args.action === 'OVERRIDE_ALLOW' && !args.session_id) {
      send(200, {
        jsonrpc: '2.0',
        id: payload.id ?? null,
        result: {
          content: [{ type: 'text', text: 'OVERRIDE_ALLOW can session_id.' }],
          structuredContent: {
            accepted: false,
            reason: 'OVERRIDE_ALLOW can session_id.',
          },
          isError: true,
        },
      });
      return;
    }

    send(200, {
      jsonrpc: '2.0',
      id: payload.id ?? null,
      result: {
        content: [{ type: 'text', text: 'OK' }],
        structuredContent: {
          accepted: true,
          reason: null,
          command_id: 'cmd-mock-1',
          published_at: new Date().toISOString(),
        },
      },
    });
  });
});

server.listen(port, '127.0.0.1', () => {
  console.log(`[mock-mcp-worker] listening http://127.0.0.1:${port}/mcp`);
});
