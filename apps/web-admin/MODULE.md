# App: `apps/web-admin`

- **Phạm vi sở hữu (AI-8):** Web Quản Trị Viên (Admin Dashboard), deploy lên Cloudflare Pages hoặc Vercel.
- **Packages dùng chung:** `@spot-telemetry/shared-types`, `@spot-telemetry/supabase-client`, `@spot-telemetry/parking-utils`.
- **Tính năng chính:**
  1. Giám sát 10 ô đỗ + KPI + khóa/bảo trì từng ô.
  2. Hàng đợi Fallback cổng: xem ảnh `ESP32-CAM`, sửa biển số mờ (`UNVERIFIED`), xác nhận mở cổng (Override) khi lệch biển số.
  3. Nút điều khiển đóng/mở thanh chắn Servo từ xa.
  4. Giám sát sức khỏe kết nối (heartbeat) của `ESP32-S3`, `STM32H7`, `ESP32-CAM`, `ESP32-P4`.
  5. Quản lý thẻ RFID & thống kê lịch sử ra/vào.
