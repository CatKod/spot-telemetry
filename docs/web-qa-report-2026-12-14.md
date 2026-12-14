# Báo cáo kiểm thử thực tế Web User & Web Admin (`2026-12-14`)

- **Phạm vi kiểm thử:** Kiểm thử end-to-end bằng trình duyệt thật trên cả 2 trang production đã deploy lên Vercel:
  - **User Web:** https://spot-telemetry-user.vercel.app/
  - **Admin Web:** https://spot-telemetry-admin.vercel.app/
- **Môi trường phần cứng tại thời điểm test:** 4 MCU thật (`esp32-s3`, `stm32h7`, `esp32-cam`, `esp32-p4`) đang chạy trực tiếp và đẩy dữ liệu lên Supabase Cloud qua Edge Function `ingest-telemetry` (không dùng `mqtt-bridge` local).

---

## 1. Tổng hợp kết quả trước khi sửa

| Ứng dụng | Trạng thái ban đầu | Console Error | HTTP Error (>= 400) | Ghi chú |
| :--- | :--- | :---: | :---: | :--- |
| **User Web** | **PASS (2 lỗi UX nhỏ)** | `0` | `0` | Realtime 10 ô đỗ, KPI, Light/Dark mode, responsive mobile/tablet/desktop đều mượt. |
| **Admin Web** | **FAIL (2 lỗi nghiêm trọng + 3 lỗi vừa/nhỏ)** | `0` | `3` endpoint (`401`, `401`, `500`) | Đọc telemetry 10 ô đỗ + 4 MCU chạy live, nhưng toàn bộ thao tác ghi/điều khiển và danh sách thẻ RFID bị lỗi. |

---

## 2. Chi tiết các lỗi phát hiện được & Phương án sửa

### [LỖI 1 — Nghiêm trọng · Admin Web API] `POST /api/gate-command` trả `500 FUNCTION_INVOCATION_FAILED`
- **Triệu chứng:** Bấm **"Mở thanh chắn"** → xác nhận hoặc **"Đóng thanh chắn"** đều trả HTTP `500` trên Vercel (`hkg1`), UI hiện `"Thao tác thất bại — May chu dieu khien tra ve loi 500."`.
- **Nguyên nhân gốc (từ Vercel Runtime Logs):**
  ```text
  Error [ERR_MODULE_NOT_FOUND]: Cannot find module '/var/task/apps/web-admin/src/server/gate-command.ts'
  imported from /var/task/apps/web-admin/api/gate-command.js
  ```
  Vercel biên dịch `api/gate-command.ts` thành `.js` nhưng đường dẫn import tương đối đuôi `.ts` không tồn tại ở runtime trong `/var/task/`. Ngoài ra `spot-telemetry-mcp` chưa có secret MQTT nên cần hỗ trợ publish thẳng MQTT từ Vercel Function.
- **Cách sửa:**
  1. Viết lại `apps/web-admin/api/gate-command.ts` **tự chứa hoàn toàn (self-contained)**, không import file `.ts` ngoài thư mục `api/`.
  2. Thêm `mqtt` vào `apps/web-admin/package.json` và cấu hình biến môi trường `MQTT_URL`, `MQTT_USER`, `MQTT_PASS`, `MQTT_TOPIC_PREFIX` (dạng `encrypted` cho password) trên Vercel `spot-telemetry-admin` để `POST /api/gate-command` publish trực tiếp lệnh `OPEN_SERVO` / `CLOSE_SERVO` / `OVERRIDE_ALLOW` tới `spot-telemetry/gate/command` (QoS 1), đồng thời giữ fallback proxy sang `MCP_WORKER_URL`.

### [LỖI 2 — Nghiêm trọng · Admin Web Auth/RLS] Lỗi `401 permission denied` trên `rfid_cards` và `parking_slots`
- **Triệu chứng:**
  - `GET /rest/v1/rfid_cards` → **HTTP 401** (`permission denied for table rfid_cards`).
  - `PATCH /rest/v1/parking_slots?slot_number=eq.1` khi bấm **"Khóa bảo trì"** → **HTTP 401** (`permission denied for table parking_slots`).
  - Không có trang đăng nhập Admin (`/login` trả `404`), toàn bộ truy vấn chạy bằng `anon` key.
- **Nguyên nhân gốc:** `contracts/database/0002_rls_grants.sql` chỉ cấp quyền `SELECT` bảng `rfid_cards` và `UPDATE` bảng `parking_slots` / `parking_sessions` cho role `authenticated`, chặn hoàn toàn role `anon`.
- **Cách sửa:** Tạo và áp dụng migration `contracts/database/0003_admin_demo_grants.sql` lên Supabase cấp quyền demo cho dashboard bảo vệ đồ án (`SELECT` trên `rfid_cards`, `UPDATE` trên `parking_slots` và `parking_sessions` cho `anon` kèm RLS policy rõ ràng).

### [LỖI 3 — Trung bình · Admin Web UX] Ẩn lỗi `rfid_cards` thành trạng thái rỗng gây hiểu nhầm
- **Triệu chứng:** Khi `rfid_cards` trả `401`, thẻ "Quản lý thẻ RFID" hiện `"0/0 đang dùng — Chưa có thẻ RFID nào được đăng ký trong hệ thống"` thay vì báo lỗi.
- **Nguyên nhân gốc:** `listRfidCards()` trong `apps/web-admin/src/lib/data.ts` nuốt lỗi (`if (error || !data) return [];`).
- **Cách sửa:** Ném lỗi (`throw new Error(error.message)`) để component `RfidCards.tsx` hiển thị banner lỗi + nút **"Thử lại"** đúng thiết kế.

### [LỖI 4 — Nhỏ · Admin Web Copy] Thông báo lỗi điều khiển cổng thiếu dấu tiếng Việt
- **Triệu chứng:** Banner lỗi hiện `"May chu dieu khien tra ve loi 500."` trong khi toàn bộ UI còn lại dùng tiếng Việt có dấu.
- **Cách sửa:** Chuẩn hóa toàn bộ thông báo lỗi trong `apps/web-admin/src/lib/data.ts`, `src/server/gate-command.ts`, và `api/gate-command.ts` sang tiếng Việt có dấu nhất quán.

### [LỖI 5 — Nhỏ · Telemetry] `uptime_sec` trên `device_status` luôn đứng ở `0 giây`
- **Triệu chứng:** Mục **"Trạng thái 4 MCU"** hiển thị `Thời gian chạy: 0 giây` cho cả 4 mạch.
- **Nguyên nhân gốc:** ESP32-S3 gửi uptime (giây) qua trường `ts` trong payload heartbeat, nhưng Edge Function `supabase/functions/ingest-telemetry/index.ts` chưa ghi trường `uptime_sec` khi upsert vào `device_status`.
- **Cách sửa:** Cập nhật `ingest-telemetry` (v3) để ghi `uptime_sec` cho `esp32-s3` (từ `payload.ts` khi `< 10^9`, tức uptime tính bằng giây).

### [LỖI 6 — Nhỏ · User Web] Nút **"Nhập lại"** trong form tra cứu không xóa cảnh báo lỗi validation
- **Triệu chứng:** Nhập RFID sai (`ZZZZ` hoặc `12`) → bấm **"Tra cứu xe"** hiện hộp đỏ `"Không thể tra cứu"` → bấm **"Nhập lại"** thì 2 ô input được xóa nhưng hộp báo lỗi đỏ vẫn dính nguyên trên màn hình.
- **Nguyên nhân gốc:** `handleClear()` trong `apps/web-user/src/components/LookupForm.tsx` chỉ reset `plate`, `rfidSuffix`, `hasSearched`, chưa reset state `error` trong `useSessionLookup()`.
- **Cách sửa:** Thêm hàm `clear()` vào `useSessionLookup()` (`apps/web-user/src/lib/hooks.ts`) và gọi `clear()` trong `handleClear()`.

### [LỖI 7 — Nhỏ · User Web UX] Dán mã thẻ RFID 8 ký tự (`A1B2C3D4`) bị cắt lấy 4 ký tự ĐẦU thay vì 4 ký tự CUỐI
- **Triệu chứng:** Ô `"4 ký tự cuối thẻ RFID"` đặt `maxLength={4}`, nên khi người dùng dán nguyên UID `A1B2C3D4` thì trình duyệt cắt lấy `A1B2` (4 ký tự đầu) thay vì `C3D4` (4 ký tự cuối).
- **Cách sửa:** Đổi `maxLength={16}` và tự động chuẩn hóa trong `onChange`: loại bỏ ký tự khoảng trắng/`-` và khi độ dài > 4 ký tự thì tự lấy **4 ký tự cuối** (`.slice(-4)`), viết hoa.

---

## 3. Trạng thái sau khi sửa & kiểm thử lại trên trình duyệt

Đã triển khai bản sửa lên Vercel (commit `73f8254`), Supabase (`0003_admin_demo_grants` + Edge Function `ingest-telemetry` v4) và kiểm thử lại trực tiếp cả 2 trang bằng trình duyệt thật:

| Ứng dụng | Trạng thái sau sửa | Console Error | HTTP Error (>= 400) | Kết quả xác minh thực tế |
| :--- | :---: | :---: | :---: | :--- |
| **User Web** (`spot-telemetry-user.vercel.app`) | **PASS 100%** | `0` | `0` (36/36 request `200 OK`) | Nút **"Nhập lại"** xóa sạch cả input lẫn hộp báo lỗi đỏ; dán UID 8 ký tự `A1B2C3D4` tự động lấy 4 ký tự cuối `C3D4` và query `rfid_uid=ilike.%25C3D4%25`. |
| **Admin Web** (`spot-telemetry-admin.vercel.app`) | **PASS 100%** | `0` | `0` (50/50 request `200/204`) | **Thẻ RFID:** `GET /rfid_cards` `200 OK` hiện đủ `3/3 đang dùng` (`A1B2C3D4`, `B2C3D4E5`, `DEADBEEF`), lọc/tìm kiếm chuẩn.<br>**Khóa bảo trì Ô 01:** `PATCH /parking_slots` `204` khóa sang `Bảo trì` và mở khóa lại `Trống` thành công.<br>**Điều khiển thanh chắn Servo:** `POST /api/gate-command` trả `200 OK` (`accepted: true`, đã publish MQTT cho cả lệnh mở & đóng).<br>**4 MCU:** `4/4 trực tuyến`, `Thời gian chạy` đếm sống (`11 phút 11 giây` → `12 phút 1 giây`). |
