/**
 * Mock PostgREST cho kiểm chứng UI thu cong (khong can Supabase that).
 *
 * Chay: node tools/mock-supabase-server.mjs [port]
 * Sau do tro `VITE_SUPABASE_URL=http://127.0.0.1:<port>` vao app web.
 */

import { createServer } from 'node:http';

const port = Number(process.argv[2] ?? 54321);

const now = new Date().toISOString();

const TABLES = {
  parking_slots: Array.from({ length: 10 }, (_, i) => ({
    slot_number: i + 1,
    row_group: i < 5 ? 1 : 2,
    status: i === 2 ? 'OCCUPIED' : i === 4 ? 'MAINTENANCE' : 'FREE',
    is_locked: i === 4,
    updated_at: now,
  })),
  parking_sessions: [
    {
      id: 'sess-1',
      rfid_uid: 'A1B2C3D4',
      plate_in: '51A12345',
      plate_out: null,
      plate_verified: true,
      plate_image_in_url: null,
      plate_image_out_url: null,
      status: 'ACTIVE',
      time_in: new Date(Date.now() - 5_400_000).toISOString(),
      time_out: null,
      fee_amount: 0,
      admin_note: null,
    },
    {
      id: 'sess-2',
      rfid_uid: 'B2C3D4E5',
      plate_in: null,
      plate_out: null,
      plate_verified: false,
      plate_image_in_url: null,
      plate_image_out_url: null,
      status: 'ALERT_MISMATCH',
      time_in: new Date(Date.now() - 900_000).toISOString(),
      time_out: null,
      fee_amount: 0,
      admin_note: 'OCR khong doc duoc bien so',
    },
  ],
  gate_events: [
    {
      id: 1,
      direction: 'IN',
      rfid_uid: 'A1B2C3D4',
      detected_plate: '51A12345',
      matched_session_id: 'sess-1',
      action_taken: 'OPENED_AUTO',
      image_url: null,
      created_at: new Date(Date.now() - 5_000_000).toISOString(),
    },
    {
      id: 2,
      direction: 'OUT',
      rfid_uid: 'B2C3D4E5',
      detected_plate: '51A99999',
      matched_session_id: 'sess-2',
      action_taken: 'DENIED_MISMATCH',
      image_url: null,
      created_at: new Date(Date.now() - 900_000).toISOString(),
    },
  ],
  device_status: [
    {
      device_id: 'esp32-s3',
      is_online: true,
      rssi: -58,
      uptime_sec: 3600,
      last_error: null,
      last_seen: now,
    },
    {
      device_id: 'stm32h7',
      is_online: true,
      rssi: -64,
      uptime_sec: 3600,
      last_error: null,
      last_seen: now,
    },
    {
      device_id: 'esp32-cam',
      is_online: false,
      rssi: null,
      uptime_sec: 0,
      last_error: 'uart timeout',
      last_seen: new Date(Date.now() - 120_000).toISOString(),
    },
    {
      device_id: 'esp32-p4',
      is_online: true,
      rssi: -71,
      uptime_sec: 3600,
      last_error: null,
      last_seen: now,
    },
  ],
  rfid_cards: [
    {
      uid: 'A1B2C3D4',
      label: 'Xe 1',
      default_plate: '51A12345',
      is_master: false,
      is_active: true,
      created_at: now,
    },
    {
      uid: 'DEADBEEF',
      label: 'The Master',
      default_plate: null,
      is_master: true,
      is_active: true,
      created_at: now,
    },
  ],
};

const server = createServer((req, res) => {
  const url = req.url ?? '/';
  const [path, query = ''] = url.split('?');

  res.setHeader('access-control-allow-origin', '*');
  res.setHeader('access-control-allow-headers', '*');
  res.setHeader('access-control-allow-methods', 'GET,POST,PATCH,DELETE,OPTIONS');
  if (req.method === 'OPTIONS') {
    res.writeHead(204);
    res.end();
    return;
  }

  if (!path.startsWith('/rest/v1/')) {
    res.writeHead(200, { 'content-type': 'application/json' });
    res.end('[]');
    return;
  }

  const table = path.replace('/rest/v1/', '');
  let rows = TABLES[table] ?? [];

  // Ho tro filter `col=eq.value` va `col=ilike.*value*`.
  for (const part of query.split('&')) {
    const [col, expr] = part.split('=');
    if (!col || !expr) continue;
    if (['select', 'order', 'limit', 'offset'].includes(col)) continue;
    const eq = /^eq\.(.*)$/.exec(expr);
    const ilike = /^ilike\.(.*)$/.exec(expr);
    if (eq) {
      rows = rows.filter((r) => String(r[col]) === decodeURIComponent(eq[1]));
    } else if (ilike) {
      const needle = decodeURIComponent(ilike[1]).replace(/^[%*]|[%*]$/g, '').toLowerCase();
      rows = rows.filter((r) => String(r[col] ?? '').toLowerCase().includes(needle));
    }
  }

  const limit = Number(new URLSearchParams(query).get('limit') ?? 0);
  if (limit > 0) rows = rows.slice(0, limit);

  res.writeHead(200, { 'content-type': 'application/json' });
  res.end(JSON.stringify(rows));
});

server.listen(port, '127.0.0.1', () => {
  console.log(`[mock-supabase] http://127.0.0.1:${port}`);
});
