# Service: `services/mcp-worker`

- **Phạm vi sở hữu (AI-6):** MCP Server triển khai trên Cloudflare Worker.
- **Repo mẫu tham khảo:** `D:\GitHub\Smart_Power_Outlet\mcp_worker`
- **Contract tham chiếu:**
  - `../../contracts/mcp-tools/tools.json`
  - `../../contracts/database/schema.sql`
- **Nhiệm vụ chính:**
  1. Cung cấp các MCP tools (`get_parking_status`, `get_active_sessions`, `get_gate_events`, `get_device_health`, `control_gate_servo`).
  2. Kết nối Supabase REST API từ Cloudflare Worker (không dùng Node-only SDK nếu không tương thích edge runtime).
