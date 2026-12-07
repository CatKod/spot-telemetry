# App: `apps/web-user`

- **Phạm vi sở hữu (AI-7):** Web Người Dùng (Public / User Web), deploy lên Cloudflare Pages hoặc Vercel.
- **Packages dùng chung:** `@spot-telemetry/shared-types`, `@spot-telemetry/supabase-client`, `@spot-telemetry/parking-utils`.
- **Tính năng chính:**
  1. Bảng trạng thái 10 ô đỗ real-time (`Còn trống: X / 10`, banner `FULL`).
  2. Tra cứu nhanh xe đang gửi theo biển số hoặc 4 số cuối thẻ RFID.
  3. Hướng dẫn quy trình quẹt thẻ + quét biển số tại cổng.
