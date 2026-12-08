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
