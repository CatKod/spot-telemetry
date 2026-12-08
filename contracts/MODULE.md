# Module: `contracts`

- **Pham vi so huu:** Kien truc su / 1 phien chinh. **READ-ONLY** khi nhieu AI code song song.
- **Noi dung:**
  1. `database/0001_schema.sql` — enum, 5 bang, index, trigger, seed.
  2. `database/0002_rls_grants.sql` — RLS, grants theo role, storage bucket, realtime publication.
  3. `database/types.ts` — TypeScript types sinh tu schema.
  4. `mqtt-topics/` — 4 topic + JSON Schema payload.
  5. `uart-protocol/` — JSON Schema cho 4 nhanh UART.
  6. `mcp-tools/tools.json` — input + output schema cho 5 MCP tool.
- **Verify:** `pnpm contracts:check` (validate JSON Schema + apply SQL 2 lan vao Postgres that).
- **Quy tac:** moi thay doi o day phai duoc thong nhat truoc roi thong bao lai cho cac luong.
