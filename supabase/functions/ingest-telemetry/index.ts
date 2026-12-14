import "jsr:@supabase/functions-js/edge-runtime.d.ts";

/**
 * Supabase Edge Function: ingest-telemetry
 *
 * Nhan telemetry truc tiep tu ESP32-S3 Gateway qua HTTPS (thay the hoan toan
 * services/mqtt-bridge chay local tren may tinh).
 *
 * POST /functions/v1/ingest-telemetry
 * Header: apikey: <SUPABASE_ANON_KEY>
 * Body:
 *   { "type": "slots",      "payload": { "slots": [{ "slot": 1, "occupied": false }, ...] } }
 *   { "type": "heartbeat",  "payload": { "gateway_rssi": -50, "nodes": { ... } } }
 *   { "type": "gate_event", "payload": { "direction": "IN", "rfid_uid": "...", "plate": "...", "plate_confidence": 0.99, "action_taken": "OPENED_AUTO" } }
 */

const SUPABASE_URL = Deno.env.get("SUPABASE_URL") ?? "";
const SERVICE_KEY = Deno.env.get("SUPABASE_SERVICE_ROLE_KEY") ?? "";
const ANON_KEY = Deno.env.get("SUPABASE_ANON_KEY") ?? "";
const INGEST_KEY = Deno.env.get("INGEST_API_KEY") ?? "";

function json(data: unknown, status = 200): Response {
  return new Response(JSON.stringify(data), {
    status,
    headers: {
      "content-type": "application/json",
      "cache-control": "no-store",
    },
  });
}

async function pgRest(path: string, method: string, body?: unknown, extraHeaders?: Record<string, string>) {
  const res = await fetch(`${SUPABASE_URL}/rest/v1/${path}`, {
    method,
    headers: {
      apikey: SERVICE_KEY,
      authorization: `Bearer ${SERVICE_KEY}`,
      "content-type": "application/json",
      ...extraHeaders,
    },
    body: body !== undefined ? JSON.stringify(body) : undefined,
  });
  const text = await res.text();
  if (!res.ok) {
    throw new Error(`PostgREST ${method} ${path} -> ${res.status}: ${text}`);
  }
  return text ? JSON.parse(text) : null;
}

Deno.serve(async (req: Request) => {
  if (req.method !== "POST") {
    return json({ ok: false, error: "Method not allowed" }, 405);
  }

  // Kiem tra apikey tu ESP32-S3 doi chieu voi bien moi truong runtime (KHONG hardcode key).
  //
  // FAIL-CLOSED co y: neu khong cau hinh duoc key nao thi tu choi, khong cho qua.
  // Ban truoc viet `validKeys.length > 0 && ...` — nghia la mot lan deploy quen dat
  // INGEST_API_KEY se mo cong ingest cho toan bo Internet, va khong co gi bao.
  // Endpoint nay ghi thang vao `parking_sessions` / `gate_events` bang service_role
  // key, nen "ho mo" o day la ho mo duong ghi du lieu nghiep vu.
  const apiKey = req.headers.get("apikey") ?? "";
  const validKeys = [INGEST_KEY, ANON_KEY, SERVICE_KEY].filter((k) => k.length > 0);
  if (validKeys.length === 0) {
    console.error("ingest-telemetry: chua cau hinh INGEST_API_KEY / SUPABASE_ANON_KEY -> tu choi moi request");
    return json({ ok: false, error: "Server not configured" }, 500);
  }
  if (!validKeys.includes(apiKey)) {
    return json({ ok: false, error: "Unauthorized" }, 401);
  }

  let body: { type?: string; payload?: Record<string, unknown> };
  try {
    body = await req.json();
  } catch {
    return json({ ok: false, error: "Invalid JSON" }, 400);
  }

  const type = body.type;
  const payload = body.payload ?? {};
  const nowIso = new Date().toISOString();

  try {
    if (type === "slots") {
      const slots = Array.isArray(payload.slots) ? payload.slots : [];
      const rows = slots
        .map((s: Record<string, unknown>) => {
          const num = Number(s.slot);
          if (!Number.isInteger(num) || num < 1 || num > 10) return null;
          return {
            slot_number: num,
            row_group: num <= 5 ? 1 : 2,
            status: s.occupied ? "OCCUPIED" : "FREE",
            updated_at: nowIso,
          };
        })
        .filter(Boolean);

      if (rows.length > 0) {
        await pgRest("parking_slots?on_conflict=slot_number", "POST", rows, {
          prefer: "resolution=merge-duplicates,return=minimal",
        });
      }
      return json({ ok: true, type: "slots", updated: rows.length });
    }

    if (type === "heartbeat") {
      const rssi = typeof payload.gateway_rssi === "number" ? Math.round(payload.gateway_rssi) : null;
      const rawTs = typeof payload.ts === "number" && payload.ts >= 0 ? Math.floor(payload.ts) : 0;
      const uptimeSec = rawTs > 0 && rawTs < 1_000_000_000 ? rawTs : 0;
      const nodes = (payload.nodes ?? {}) as Record<string, { online?: boolean; last_error?: string | null }>;
      const ids = ["esp32-s3", "stm32h7", "esp32-cam", "esp32-p4"] as const;
      const rows = ids.map((id) => {
        const info = nodes[id] ?? {};
        return {
          device_id: id,
          is_online: Boolean(info.online),
          rssi: id === "esp32-s3" ? rssi : null,
          uptime_sec: info.online ? uptimeSec : 0,
          last_error: info.last_error ?? null,
          last_seen: nowIso,
        };
      });

      await pgRest("device_status?on_conflict=device_id", "POST", rows, {
        prefer: "resolution=merge-duplicates,return=minimal",
      });
      return json({ ok: true, type: "heartbeat", updated: rows.length });
    }

    if (type === "gate_event") {
      const rfidUid = typeof payload.rfid_uid === "string" && payload.rfid_uid.trim() ? payload.rfid_uid.trim().toUpperCase() : null;
      const plate = typeof payload.plate === "string" && payload.plate.trim() ? payload.plate.trim().toUpperCase() : null;
      const conf = typeof payload.plate_confidence === "number" ? payload.plate_confidence : 0;
      const imageUrl = typeof payload.image_url === "string" ? payload.image_url : null;

      let direction: "IN" | "OUT" = payload.direction === "OUT" ? "OUT" : "IN";
      let action = typeof payload.action_taken === "string" ? payload.action_taken : "OPENED_AUTO";
      let matchedSessionId: string | null = null;

      if (rfidUid) {
        // Dam bao the RFID ton tai trong rfid_cards de tranh loi FK khi quet the moi luc demo
        await pgRest("rfid_cards?on_conflict=uid", "POST", [{
          uid: rfidUid,
          label: `The ${rfidUid}`,
          default_plate: plate,
          is_master: false,
          is_active: true,
        }], {
          prefer: "resolution=ignore-duplicates,return=minimal",
        });

        // Quyet dinh VAO / RA dua tren trang thai the RFID (khong chan theo OCR):
        // - Chua co phien ACTIVE -> IN (tao phien ACTIVE)
        // - Da co phien ACTIVE   -> OUT (ket thuc phien -> COMPLETED)
        const activeRows = await pgRest(
          `parking_sessions?rfid_uid=eq.${encodeURIComponent(rfidUid)}&status=eq.ACTIVE&select=id,time_in&limit=1`,
          "GET",
        );
        const existing = activeRows?.[0] as { id: string; time_in?: string } | undefined;

        if (!existing) {
          direction = "IN";
          if (action !== "DENIED_FULL") {
            const inserted = await pgRest("parking_sessions", "POST", [{
              rfid_uid: rfidUid,
              plate_in: plate,
              plate_verified: Boolean(plate) && conf >= 0.6,
              plate_image_in_url: imageUrl,
              status: "ACTIVE",
              time_in: nowIso,
            }], {
              prefer: "return=representation",
            });
            matchedSessionId = inserted?.[0]?.id ?? null;
          }
        } else {
          direction = "OUT";
          matchedSessionId = existing.id;
          // Tinh phi gui xe co ban: 5.000 VND / gio (toi thieu 5.000 VND)
          const elapsedMs = existing.time_in ? Math.max(0, Date.now() - Date.parse(existing.time_in)) : 0;
          const hours = Math.max(1, Math.ceil(elapsedMs / 3_600_000));
          const feeAmount = hours * 5000;
          if (action === "DENIED_MISMATCH") {
            action = "OPENED_AUTO";
          }
          await pgRest(`parking_sessions?id=eq.${encodeURIComponent(existing.id)}`, "PATCH", {
            plate_out: plate,
            plate_image_out_url: imageUrl,
            status: "COMPLETED",
            time_out: nowIso,
            fee_amount: feeAmount,
          }, {
            prefer: "return=minimal",
          });
        }
      }

      await pgRest("gate_events", "POST", [{
        direction,
        rfid_uid: rfidUid,
        detected_plate: plate,
        matched_session_id: matchedSessionId,
        action_taken: action,
        image_url: imageUrl,
        created_at: nowIso,
      }], {
        prefer: "return=minimal",
      });

      return json({ ok: true, type: "gate_event", direction, session_id: matchedSessionId });
    }

    return json({ ok: false, error: `Unknown type: ${String(type)}` }, 400);
  } catch (err) {
    const msg = err instanceof Error ? err.message : String(err);
    return json({ ok: false, error: msg }, 500);
  }
});
