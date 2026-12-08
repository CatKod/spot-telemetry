# Huong Dan Trien Khai (Deployment Guide)

## 1. Database (Supabase)

1. Tao project Supabase.
2. Mo **SQL Editor**, chay theo thu tu:
   - `contracts/database/0001_schema.sql`
   - `contracts/database/0002_rls_grants.sql`
3. Kiem tra ket qua:

```sql
-- 5 bang, 5 enum, 13 policy
select tablename from pg_tables where schemaname = 'public';
select typname from pg_type t join pg_namespace n on n.oid = t.typnamespace
 where n.nspname = 'public' and t.typtype = 'e';
select tablename, policyname, cmd, roles from pg_policies where schemaname = 'public';

-- realtime
select tablename from pg_publication_tables where pubname = 'supabase_realtime';

-- storage bucket
select id, name, public from storage.buckets;
```

4. (Tu chon) **Storage** → tao bucket `plate-images` o trang Dashboard. Neu da chay `0002_rls_grants.sql` thi bucket da duoc tao san — chi can kiem tra lai.

## 2. Bien moi truong

```bash
cp .env.example .env
```

Dien:

| Bien | Dung cho |
| :--- | :--- |
| `MQTT_HOST`, `MQTT_PORT`, `MQTT_USER`, `MQTT_PASS` | `services/mqtt-bridge` va `tools/mqtt-simulator` |
| `MQTT_TOPIC_PREFIX` | Mac dinh `spot-telemetry` |
| `SUPABASE_URL`, `SUPABASE_SERVICE_ROLE_KEY` | `services/mqtt-bridge` (server-side) |
| `SUPABASE_ANON_KEY` / `NEXT_PUBLIC_SUPABASE_URL` | `apps/web-user`, `apps/web-admin` (client-side) |
| `SUPABASE_ANON_KEY` / `EXPO_PUBLIC_SUPABASE_URL` | `apps/mobile` |

> **Khong bao gio** commit `.env`. File nay da nam trong `.gitignore`.

## 3. MQTT Bridge (`services/mqtt-bridge`)

Worker server-side: subscribe MQTT, ghi vao Supabase.

```bash
pnpm install
pnpm --filter @spot-telemetry/mqtt-bridge start
```

Kiem tra bang cach chay simulator truoc:

```bash
pnpm sim:mqtt
```

## 4. MCP Server (`services/mcp-worker`)

Deploy len Cloudflare Workers bang `wrangler deploy`. Worker goi Supabase REST API
(edge runtime — dung fetch, khong dung Node-only SDK).

Bien can set:

```bash
wrangler secret put SUPABASE_URL
wrangler secret put SUPABASE_SERVICE_ROLE_KEY
```

## 5. Web User & Web Admin (`apps/web-user`, `apps/web-admin`)

Deploy len Cloudflare Pages hoac Vercel. Build command `pnpm build`,
output theo framework (Next.js: `.next`, Vite: `dist`).

### 5.1. API route `/api/gate-command` (chi apps/web-admin)

App web **khong** publish truc tiep len MQTT. No goi route server-side
`POST /api/gate-command`, route do proxy sang MCP Worker de goi tool
`control_gate_servo` — nho vay `ADMIN_TOKEN` khong bao gio lo ra trinh duyet.

Route duoc phuc vu o hai noi, cung dung mot handler
(`apps/web-admin/src/server/gate-command.ts`):

| Moi truong | File phuc vu | Cach chay |
| :--- | :--- | :--- |
| Cloudflare Pages | `apps/web-admin/functions/api/gate-command.ts` | Pages Functions tu dong map file sang URL |
| Dev local (Vite) | `apps/web-admin/vite.config.ts` | middleware trong `configureServer` |

Bien moi truong can set (server-side — KHONG dat `VITE_`/`EXPO_PUBLIC_`):

| Bien | Y nghia |
| :--- | :--- |
| `MCP_WORKER_URL` | URL cua MCP Worker, vd `https://spot-telemetry-mcp.<subdomain>.workers.dev` |
| `ADMIN_TOKEN` | Token chung voi MCP Worker (Worker kiem tra lai quyen) |

Khoi dong dev:

```bash
# gan bien o shell truoc khi chay
MCP_WORKER_URL=https://spot-telemetry-mcp.example.workers.dev
ADMIN_TOKEN=<token-cua-ban>
pnpm web:admin
```

Ket qua tra ve:

```json
{ "accepted": true, "reason": null, "command_id": "…", "published_at": "…" }
```

| HTTP | Y nghia |
| :--- | :--- |
| `200` | Worker chap nhan lenh, da publish xuong firmware |
| `400` | Body khong hop le (thieu `action`, `OVERRIDE_ALLOW` thieu `session_id`) |
| `405` | Method khong phai `POST` |
| `502` | Worker tu choi hoac khong goi duoc |

### 5.2. Realtime

`contracts/database/0002_rls_grants.sql` §7 da them 5 bang vao publication
`supabase_realtime`. Ca 3 app subscribe bang
`@spot-telemetry/supabase-client/realtime`:

- `apps/web-user` — `parking_slots`, `parking_sessions`, `gate_events`
- `apps/web-admin` — 4 bang + `device_status`
- `apps/mobile` — `parking_slots`, `parking_sessions`, `gate_events`

Polling (10–15 giay) **van chay song song** lam fallback — khi websocket bi
chan (proxy, mang di dong) app van co du lieu.

## 6. Mobile App (`apps/mobile`)

Build Android APK / iOS bang Expo EAS hoac Flutter CLI.

---

## Phu luc: Sinh lai TypeScript types khi schema doi

```bash
npx supabase gen types typescript --local --schema public > contracts/database/types.ts
```

Sau do chay lai verify:

```bash
pnpm contracts:check
pnpm typecheck
```
