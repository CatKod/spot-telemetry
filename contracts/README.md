# Contracts (Single Source of Truth)

Thu muc nay chua toan bo chuan giao tiep dung chung giua cac luong phan cung, backend, AI va giao dien.

> **Quy tac cho Parallel AI Development:**
> Trong giai doan nhieu AI code song song cac module (`firmware/*`, `services/*`, `apps/*`), thu muc `contracts/` la **READ-ONLY**. Moi thay doi o day phai duoc thong nhat truoc o buoc kien truc hoac cap nhat tap trung roi thong bao lai cho cac luong.

## Danh sach Contracts

| # | Thu muc / File | Noi dung |
| :--- | :--- | :--- |
| 1 | `database/0001_schema.sql` | Enum, 5 bang, index, trigger `updated_at`, seed du lieu co ban. |
| 2 | `database/0002_rls_grants.sql` | RLS policies, grants theo role, storage bucket `plate-images`, realtime publication. |
| 3 | `database/types.ts` | TypeScript types sinh tu schema (`supabase gen types` shape). |
| 4 | `mqtt-topics/` | Danh sach MQTT topic + JSON Schema payload giua `ESP32-S3` ↔ `MQTT Server` ↔ `services/mqtt-bridge`. |
| 5 | `uart-protocol/` | JSON Schema cho tung khung tin nhanh UART giua 4 MCU. |
| 6 | `mcp-tools/tools.json` | Input + output schema cho 5 MCP tool cua `services/mcp-worker`. |

## Thu tu ap dung database

```bash
# SQL Editor cua Supabase: chay theo thu tu ten file
# 0001_schema.sql  ->  0002_rls_grants.sql
```

Ca hai file deu **idempotent** — chay lai nhieu lan khong loi, nen an toan khi `supabase db push` chay lai migration.

> File cu `schema.sql` da bi thay the bang `0001_schema.sql` + `0002_rls_grants.sql`.

## Mo hinh truy cap

| Role | Dung boi | Quyen |
| :--- | :--- | :--- |
| `anon` | `apps/web-user` (cong khai) | DOC: `parking_slots`, `device_status`, `gate_events`; `parking_sessions` **chi ACTIVE**. KHONG doc `rfid_cards`. |
| `authenticated` | `apps/mobile`, `apps/web-admin` | DOC tat ca; GHI theo pham vi (sessions/events/rfid_cards: insert+update; slots/device_status: update). |
| `service_role` | `services/mqtt-bridge` | FULL read/write. Co `BYPASSRLS` nen khong can policy, **nhung van can GRANT**. |

## Xac thuc contracts

```bash
pnpm install
pnpm contracts:check
```

- `pnpm contracts:validate` — parse moi JSON, compile moi JSON Schema (ajv draft 2020-12), validate payload mau, va kiem tra **tinh nhat quan giua cac contract** (enum `action_taken` / `device_node_id` phai khop giua JSON Schema va SQL).
- `pnpm contracts:verify-sql` — apply migration vao PostgreSQL that (PGlite) **hai lan lien tiep** de chung minh idempotency, roi assert: 5 bang, 5 enum, 13 policy, RLS bat tren moi bang, `anon` khong co quyen ghi, trigger `updated_at` hoat dong, partial unique index chan duplicate ACTIVE session, storage bucket + realtime publication ton tai.

## Tai lieu Supabase tham chao

Cac quyet dinh ve RLS / grants / storage / realtime trong `0002_rls_grants.sql` dua tren tai lieu chinh thuc:

- [Row Level Security](https://supabase.com/docs/guides/database/postgres/row-level-security)
- [Securing your API](https://supabase.com/docs/guides/api/securing-your-api)
- [Postgres Roles](https://supabase.com/docs/guides/database/postgres/roles)
- [Creating Buckets](https://supabase.com/docs/guides/storage/buckets/creating-buckets)
- [Storage Access Control](https://supabase.com/docs/guides/storage/security/access-control)
- [Postgres Changes](https://supabase.com/docs/guides/realtime/postgres-changes)
- [Generating TypeScript Types](https://supabase.com/docs/guides/api/rest/generating-types)
