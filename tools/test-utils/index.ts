/**
 * Mock PostgREST cho integration test — khong can Supabase that.
 *
 * Ho tro du du nhung can bridge can:
 *   - `GET /rest/v1/<table>?col=eq.value&col2=eq.value2` -> loc theo bo loc.
 *   - `POST /rest/v1/<table>` voi body array/object -> insert, tra ve rows neu
 *     client gui header `Prefer: return=representation`.
 *   - `PATCH /rest/v1/<table>?...` -> update theo bo loc, tra ve rows da update
 *     neu co `Prefer: return=representation`.
 *
 * Dung khi khong co phan cung: broker that + DB that.
 */

import { createServer, type Server, type IncomingHttpHeaders } from 'node:http';
import { createServer as createNetServer, type Server as NetServer } from 'node:net';
import type { AddressInfo } from 'node:net';
import { Aedes } from 'aedes';

export interface TestBroker {
  port: number;
  host: string;
  url: string;
  /** Topic -> payload moi nhat nhan duoc tu subscriber. */
  received: Map<string, string>;
  /** Topic -> payload da publish len broker. */
  published: Map<string, string>;
  close: () => Promise<void>;
  waitFor: (topic: string, timeoutMs?: number) => Promise<string | null>;
}

export async function startTestBroker(): Promise<TestBroker> {
  const aedes = await Aedes.createBroker();
  const published = new Map<string, string>();

  aedes.on('publish', (packet, client) => {
    if (!client) return; // retain store, bo qua
    published.set(packet.topic, packet.payload.toString('utf8'));
  });

  // aedes phai dung net.createServer (khong phai http) cho MQTT 3.1.1/5.
  const server: NetServer = createNetServer(aedes.handle);
  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const port = (server.address() as AddressInfo).port;

  const received = new Map<string, string>();

  return {
    port,
    host: '127.0.0.1',
    url: `mqtt://127.0.0.1:${port}`,
    received,
    published,
    async close() {
      await new Promise<void>((resolve) => aedes.close(() => resolve()));
      await new Promise<void>((resolve) => server.close(() => resolve()));
    },
    async waitFor(topic: string, timeoutMs = 3000) {
      const deadline = Date.now() + timeoutMs;
      while (Date.now() < deadline) {
        if (received.has(topic)) return received.get(topic)!;
        await new Promise((r) => setTimeout(r, 25));
      }
      return null;
    },
  };
}

// ---------------------------------------------------------------------------
// Mock PostgREST
// ---------------------------------------------------------------------------

type Row = Record<string, unknown>;

export interface TestSupabase {
  port: number;
  host: string;
  url: string;
  anonKey: string;
  serviceRoleKey: string;
  /** Log moi request (method, path, body). */
  requests: Array<{
    method: string;
    path: string;
    body: unknown;
    headers: IncomingHttpHeaders;
  }>;
  /** Du lieu trong bang gia lap — test co the seed truc tiep. */
  tables: Map<string, Row[]>;
  /** Reset du lieu nhung giu log requests. */
  reset: () => void;
  close: () => Promise<void>;
}

/**
 * Parse PostgREST query string: `col=eq.value&col2=eq.other`.
 * Bo qua cac tham so dieu khien (`select`, `order`, `limit`, `offset`, `on_conflict`...)
 * — chung khong phai dieu kien loc du lieu.
 */
const CONTROL_PARAMS = new Set([
  'select',
  'order',
  'limit',
  'offset',
  'on_conflict',
  'columns',
]);

function parseFilters(
  query: string
): Array<{ col: string; op: 'eq' | 'ilike'; value: string }> {
  if (!query) return [];
  const filters: Array<{ col: string; op: 'eq' | 'ilike'; value: string }> = [];
  for (const part of query.split('&')) {
    const [col, expr] = part.split('=');
    if (!col || !expr) continue;
    if (CONTROL_PARAMS.has(col)) continue;

    const eq = /^eq\.(.*)$/.exec(expr);
    if (eq) {
      filters.push({ col, op: 'eq', value: decodeURIComponent(eq[1]!) });
      continue;
    }
    // `ilike.*value*` -> so khop chuoi chua `value` (khong phan biet hoa thuong).
    const ilike = /^ilike\.(.*)$/.exec(expr);
    if (ilike) {
      const raw = decodeURIComponent(ilike[1]!);
      filters.push({ col, op: 'ilike', value: raw.replace(/^[%*]|[%*]$/g, '') });
    }
  }
  return filters;
}

function matchesFilters(
  row: Row,
  filters: Array<{ col: string; op: 'eq' | 'ilike'; value: string }>
): boolean {
  return filters.every(({ col, op, value }) => {
    const cell = row[col];
    if (cell === undefined || cell === null) return false;
    const text = String(cell);
    return op === 'eq' ? text === value : text.toLowerCase().includes(value.toLowerCase());
  });
}

export async function startTestSupabase(): Promise<TestSupabase> {
  const requests: TestSupabase['requests'] = [];
  const tables = new Map<string, Row[]>();
  let eventCounter = 0;

  const server: Server = createServer((req, res) => {
    let raw = '';
    req.on('data', (c) => (raw += c));
    req.on('end', () => {
      const fullUrl = req.url ?? '/';
      const [path, query = ''] = fullUrl.split('?');
      const cleanPath = path ?? '/';

      let body: unknown = raw;
      try {
        body = raw ? JSON.parse(raw) : null;
      } catch {
        /* giu raw */
      }
      requests.push({
        method: req.method ?? 'GET',
        path: cleanPath,
        body,
        headers: req.headers,
      });

      const prefer = String(req.headers.prefer ?? '');
      const wantsRows = prefer.includes('return=representation');
      // `maybeSingle()` / `single()` gui Accept: application/vnd.pgrst.object+json
      // -> PostgREST tra OBJECT (404/null neu khong co dong).
      const wantsObject = String(req.headers.accept ?? '').includes('vnd.pgrst.object');

      // Chi xu ly duong dan PostgREST.
      if (!cleanPath.startsWith('/rest/v1/')) {
        res.writeHead(200, { 'content-type': 'application/json' });
        res.end('[]');
        return;
      }

      const table = cleanPath.replace('/rest/v1/', '');
      const filters = parseFilters(query);

      if (req.method === 'GET') {
        const rows = (tables.get(table) ?? []).filter((r) => matchesFilters(r, filters));
        if (wantsObject) {
          if (rows.length === 0) {
            res.writeHead(406, { 'content-type': 'application/json' });
            res.end(JSON.stringify({ code: 'PGRST116', details: 'Khong tim thay dong', hint: null, message: 'No rows found' }));
            return;
          }
          res.writeHead(200, { 'content-type': 'application/json' });
          res.end(JSON.stringify(rows[0]));
          return;
        }
        res.writeHead(200, { 'content-type': 'application/json' });
        res.end(JSON.stringify(rows));
        return;
      }

      if (req.method === 'POST') {
        const incoming = (Array.isArray(body) ? body : [body]) as Row[];

        /*
         * PostgREST upsert: `Prefer: resolution=merge-duplicates` +
         * `?on_conflict=<col>` nghia la dong trung khoa duoc CAP NHAT, khong
         * phai them dong moi. Ban truoc bo qua ca hai, nen `upsert` cua bridge
         * (dung `onConflict: 'slot_number'`) sinh ra 20 dong parking_slots thay
         * vi 10 — mot loi cua mock, nhung no lam moi assertion ve trang thai o
         * do sai theo, va mot test do khong con chung minh duoc gi.
         */
        const onConflict = new URL(req.url ?? '/', 'http://x').searchParams.get('on_conflict');
        const mergeDuplicates =
          typeof req.headers.prefer === 'string' &&
          req.headers.prefer.includes('resolution=merge-duplicates');

        const keyOf = (row: Row): string | null => {
          if (onConflict) {
            const cols = onConflict.split(',').map((c) => c.trim());
            if (cols.every((c) => row[c] !== undefined)) {
              return cols.map((c) => String(row[c])).join('\u0000');
            }
            return null;
          }
          return row.id !== undefined ? String(row.id) : null;
        };

        const existing = tables.get(table) ?? [];
        const out: Row[] = [];

        for (const raw of incoming) {
          eventCounter += 1;
          const row = { id: raw.id ?? `gen-${eventCounter}`, ...raw } as Row;
          const key = mergeDuplicates ? keyOf(row) : null;
          const idx = key === null ? -1 : existing.findIndex((e) => keyOf(e) === key);

          if (idx >= 0) {
            existing[idx] = { ...existing[idx], ...row };
            out.push(existing[idx]);
          } else {
            existing.push(row);
            out.push(row);
          }
        }
        tables.set(table, existing);

        if (wantsObject) {
          res.writeHead(201, { 'content-type': 'application/json' });
          res.end(JSON.stringify(out[0] ?? null));
          return;
        }
        res.writeHead(201, { 'content-type': 'application/json' });
        res.end(JSON.stringify(wantsRows ? out : []));
        return;
      }

      if (req.method === 'PATCH') {
        const patch = (body ?? {}) as Row;
        const existing = tables.get(table) ?? [];
        const updated: Row[] = [];
        const next = existing.map((row) => {
          if (!matchesFilters(row, filters)) return row;
          const merged = { ...row, ...patch };
          updated.push(merged);
          return merged;
        });
        tables.set(table, next);
        if (wantsObject) {
          res.writeHead(200, { 'content-type': 'application/json' });
          res.end(JSON.stringify(updated[0] ?? null));
          return;
        }
        res.writeHead(200, { 'content-type': 'application/json' });
        res.end(JSON.stringify(wantsRows ? updated : []));
        return;
      }

      if (req.method === 'DELETE') {
        const existing = tables.get(table) ?? [];
        tables.set(table, existing.filter((r) => !matchesFilters(r, filters)));
        res.writeHead(200, { 'content-type': 'application/json' });
        res.end('[]');
        return;
      }

      res.writeHead(200, { 'content-type': 'application/json' });
      res.end('[]');
    });
  });

  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const port = (server.address() as AddressInfo).port;

  return {
    port,
    host: '127.0.0.1',
    url: `http://127.0.0.1:${port}`,
    anonKey: 'test-anon-key',
    serviceRoleKey: 'test-service-role-key',
    requests,
    tables,
    reset() {
      requests.length = 0;
      tables.clear();
    },
    async close() {
      await new Promise<void>((resolve) => server.close(() => resolve()));
    },
  };
}
