# Ý Tưởng & Kiến Trúc Tổng Thể: Hệ Thống Bãi Đỗ Xe Thông Minh (`spot-telemetry`)

Tài liệu này hệ thống hóa toàn bộ kiến trúc phần cứng, truyền thông, nghiệp vụ, backend, AI/MCP và giao diện người dùng cho **mô hình đồ án môn học** bãi đỗ xe thông minh (quy mô 10 chỗ đỗ).

---

## 1. Tổng quan kiến trúc hệ thống

```mermaid
flowchart LR
    subgraph Edge["Tầng Phần Cứng / Edge (Mô hình 10 ô + 1 cổng)"]
        IR["2x Line Sensor (5 IR/bộ)<br/>10 ô đỗ xe"]
        US["Cảm biến siêu âm<br/>(Phát hiện xe trước cổng)"]
        RFID["Module RFID<br/>(Quẹt thẻ)"]
        SERVO["Servo<br/>(Thanh chắn Barrier)"]
        RELAY["Relay (Tùy chọn)<br/>(Đèn trợ sáng CAM / Còi)"]
        TFT["Màn hình 3.5 inch TFT<br/>(Hiển thị cổng và bãi)"]

        H7["STM32H7 (Không Wi-Fi)<br/>Thu thập I/O & Điều khiển"]
        CAM["ESP32-CAM<br/>Edge AI Biển số"]
        S3["ESP32-S3<br/>MQTT Gateway Trung Tâm"]
        P4["ESP32-P4 + Màn 2.7 inch MIPI<br/>Embedded Chatbot (Offline)"]

        IR --> H7
        US --> H7
        RFID --> H7
        H7 --> SERVO
        H7 --> RELAY
        H7 --> TFT

        H7 <-->|UART| S3
        CAM -->|UART: Biển số| S3
        US -.->|Trigger chụp| CAM
        S3 <-->|UART: Context/Tool| P4
    end

    subgraph Transport["Tầng Truyền Thông"]
        MQTT["MQTT Server Riêng<br/>(Cấu hình qua .env)"]
    end

    subgraph Cloud["Tầng Server, AI & Dữ Liệu"]
        SRV["Backend Bridge / Worker"]
        SB["Supabase<br/>(PostgreSQL + Auth + Realtime)"]
        MCP["MCP Server<br/>(Cloudflare Worker)"]
    end

    subgraph Clients["Tầng Ứng Dụng"]
        APP["Mobile App<br/>(Android & iOS)"]
        WEB_U["Web Người Dùng"]
        WEB_A["Web Quản Trị Viên"]
        AI_CLIENT["AI Agent / LLM Client"]
    end

    S3 <-->|Wi-Fi / MQTT| MQTT
    MQTT <--> SRV
    SRV <--> SB
    SB -->|Realtime / API| APP
    SB -->|Realtime / API| WEB_U
    SB -->|Realtime / API| WEB_A

    MCP <--> SB
    AI_CLIENT <--> MCP
```

---

## 2. Danh mục Phần cứng & Phân vai

### 2.1. Cảm biến & Cơ cấu chấp hành (Mô hình 10 chỗ đỗ + 1 cổng)

| Thành phần                                     | Số lượng         | Vai trò trong mô hình                                                                                                            |
| :--------------------------------------------- | :--------------- | :------------------------------------------------------------------------------------------------------------------------------- |
| **Cảm biến dò line (5 mắt hồng ngoại/module)** | 2 bộ (10 mắt IR) | Xác định trạng thái **có xe / trống** cho 10 ô đỗ xe trên sa bàn.                                                                |
| **Cảm biến siêu âm**                           | 1                | Đặt trước thanh chắn để phát hiện xe đến. Chỉ kích hoạt `ESP32-CAM` chụp & quét biển số khi xác nhận có xe, tránh quét liên tục. |
| **ESP32-CAM**                                  | 1                | Edge AI: chụp ảnh và nhận diện biển số xe (LPR/ANPR) khi có trigger.                                                             |
| **Module RFID**                                | 1                | Quẹt thẻ xác thực xe ra/vào tại cổng.                                                                                            |
| **Servo**                                      | 1                | Đóng/mở thanh chắn (barrier) cho mô hình đồ án.                                                                                  |

#### Gợi ý mở rộng thêm cho mô hình đồ án (tăng tính trực quan khi chấm điểm)

* **Chế độ Bãi đầy (Full Parking):** Khi 10/10 ô đều có xe, màn hình 3.5" TFT báo `FULL` và Servo từ chối mở cho xe vào thêm (trừ khi Admin mở thủ công).
* **Chống kẹp thanh chắn (Anti-crush):** Sau khi mở Servo cho xe đi qua, chờ cảm biến siêu âm hết vật cản + thêm 1–2 giây mới hạ thanh chắn.

---

### 2.2. Hệ thống 4 MCU & Giao tiếp UART

Hệ thống sử dụng **4 MCU**, giao tiếp nội bộ với nhau qua **UART** và **chỉ có duy nhất** `ESP32-S3` **phụ trách đẩy/nhận dữ liệu với MQTT Server**.

| MCU | Kết nối | Vai trò chính |
| :--- | :--- | :--- |
| **STM32H7** *(không Wi-Fi)* | Đọc 10 IR, siêu âm, RFID; điều khiển Servo, Relay, màn hình **3.5" TFT**; UART ↔ `ESP32-S3` | **Bộ điều phối I/O thời gian thực:** Gom toàn bộ cảm biến, xử lý chống nhiễu (debounce), điều khiển đóng/mở thanh chắn, hiển thị trạng thái bãi xe ra màn 3.5" TFT. |
| **ESP32-CAM** | Camera; UART → `ESP32-S3` (hoặc STM32H7) | **Edge AI Biển số:** Ngủ/chờ cho đến khi có trigger có xe đến -> chụp ảnh -> OCR biển số -> gửi chuỗi biển số qua UART cho `ESP32-S3`. |
| **ESP32-S3** | Wi-Fi; UART ↔ `STM32H7`, `ESP32-CAM`, `ESP32-P4` | **MQTT Gateway Trung Tâm:** Gom dữ liệu từ các MCU qua UART, đóng gói JSON đẩy lên MQTT Server riêng; đồng thời nhận lệnh từ Server (mở cổng từ xa, đồng bộ cấu hình) truyền xuống STM32H7 và cấp dữ liệu thực tế cho ESP32-P4. |
| **ESP32-P4 + Màn hình 2.7" MIPI** | Màn hình MIPI; UART ↔ `ESP32-S3` | **Embedded Chatbot (Offline):** Chạy mô hình ngôn ngữ siêu nhỏ tại chỗ, hiển thị giao diện hỏi đáp trên màn hình 2.7" MIPI. |

---

## 3. Đề xuất Luồng nghiệp vụ Cổng ra/vào & Xử lý lỗi (Fallback)

Với mô hình đồ án có cả **RFID** và **ESP32-CAM**, phương án tối ưu nhất để vừa đảm bảo **an ninh (đối chiếu thẻ + biển số)** vừa **không bị kẹt cổng khi demo** là: **"RFID làm khóa chính, Biển số làm lớp xác thực & đối chiếu"**.

### 3.1. Luồng xe VÀO

1. **Siêu âm** phát hiện có xe đến trước thanh chắn -> kích hoạt **ESP32-CAM** (và bật đèn trợ sáng qua Relay nếu có) để chụp & nhận diện biển số (`plate_in`).
2. Người dùng quẹt thẻ **RFID** (`rfid_uid`).
3. **Kiểm tra điều kiện:**
   * Bãi còn chỗ trống (< 10/10) và thẻ hợp lệ -> **STM32H7 mở Servo**.
   * Đẩy bản ghi lên server qua `ESP32-S3`: `(rfid_uid, plate_in, time_in, status=ACTIVE)`.
4. **Fallback nếu CAM đọc sai / mờ / timeout lúc vào:**
   * Vẫn cho mở cổng theo RFID để không gây ùn tắc khi demo.
   * Đánh dấu bản ghi `plate_verified = false` (hoặc `UNKNOWN`) và gửi cảnh báo lên **Web Quản Trị Viên** để Admin có thể nhập/sửa lại biển số thủ công.

### 3.2. Luồng xe RA

1. **Siêu âm** phát hiện xe đến cổng ra -> **ESP32-CAM** chụp & đọc biển số (`plate_out`).
2. Người dùng quẹt thẻ **RFID** (`rfid_uid`).
3. **Đối chiếu với phiên đang gửi (**`ACTIVE`**):**
   * **Trường hợp khớp:** `plate_out` khớp `plate_in` (nên cho phép sai số nhẹ theo *fuzzy match / Levenshtein* khoảng 1 ký tự để chịu lỗi OCR như `8` vs `B`, `0` vs `O`) -> **Mở Servo tự động**, đóng phiên gửi xe, tính thời gian/phí đỗ.
   * **Fallback nếu không khớp / mờ (nghi ngờ tráo thẻ hoặc lỗi CAM):**
     * Không tự động mở Servo, hiển thị cảnh báo lên **màn hình 3.5" TFT** và **Web Admin**.
     * Admin kiểm tra trên Web Admin và bấm **"Xác nhận mở cổng"** (gửi lệnh MQTT -> `ESP32-S3` -> `STM32H7` -> mở Servo), hoặc dùng **thẻ RFID Master** quẹt trực tiếp tại mô hình để mở khẩn cấp.

---

## 4. Tầng Truyền thông & Backend

* **MQTT Server riêng:**
  * Sử dụng server MQTT riêng đã được cấp.
  * Thông tin kết nối (`MQTT_HOST`, `MQTT_PORT`, `MQTT_USER`, `MQTT_PASS`, `MQTT_TOPIC_PREFIX`, ...) sẽ được cấu hình tập trung trong file `.env` (không hardcode vào source code).
* **Cơ sở dữ liệu & Backend (Supabase):**
  * Lưu trữ: trạng thái 10 ô đỗ (`slots`), lịch sử phiên gửi xe (`parking_sessions`), danh sách thẻ RFID (`rfid_cards`), log thiết bị & cảnh báo (`device_logs`).
  * Đẩy cập nhật real-time tới Web và Mobile App thông qua **Supabase Realtime**.
* **Triển khai (Deploy):** **Cloudflare** hoặc **Vercel**.

---

## 5. Tầng AI: MCP Server & Embedded Chatbot (`ESP32-P4`)

### 5.1. MCP Server trên Cloudflare Worker

* Triển khai trên **Cloudflare Worker**, kết nối tới Supabase để cung cấp các tool cho AI Agent (tra cứu số chỗ trống, lịch sử ra/vào, kiểm tra trạng thái thiết bị, thống kê).
* *Repo tham khảo đã có:* `D:\GitHub\Smart_Power_Outlet\mcp_worker`

### 5.2. Embedded Chatbot trên ESP32-P4 (`D:\GitHub\cactus`)

* **Hiện trạng kỹ thuật:** Mô hình trong `D:\GitHub\cactus` siêu nhỏ (~50MB, tối ưu có thể xuống ~28MB), đủ khả năng chạy hoàn toàn **offline** trên thiết bị nhúng để trả lời các câu hỏi đơn giản từ tập dữ liệu có sẵn mà không cần kết nối mạng.
* **Ghi chú mở rộng — Khả năng lấy số liệu thực tế (Tool Use / Live Data):**
  * Mô hình 28–50MB hoàn toàn **có thể** trả lời dựa trên số liệu thực tế của bãi xe (thay vì chỉ trả lời cứng trên dữ liệu tĩnh), bằng một trong hai kỹ thuật nhẹ sau:
    1. **Bơm ngữ cảnh qua UART (Context Injection — Khuyên dùng):** `ESP32-S3` gửi định kỳ (hoặc khi có thay đổi) một chuỗi JSON trạng thái cực gọn sang `ESP32-P4` qua UART (ví dụ: `{"free":3,"occupied":[1,2,4,5,6,7,8],"gate":"closed"}`). Firmware trên `ESP32-P4` ghép chuỗi này vào *System Prompt / Context* ngay trước khi suy luận -> model offline chỉ cần đọc số liệu thực từ context để trả lời chính xác, **vẫn không cần Internet**.
    2. **Kích hoạt công cụ bằng Tag (Lightweight Tool Routing):** Quy ước model xuất ra một từ khóa đặc biệt khi cần dữ liệu động (ví dụ: `[CMD:GET_SLOTS]` hoặc `[CMD:CHECK_CARD]`). Code C/C++ trên `ESP32-P4` bắt tag này, gửi yêu cầu qua UART sang `ESP32-S3` để lấy dữ liệu thực tế từ cache/Supabase, rồi đưa kết quả lại cho model sinh câu trả lời.

---

## 6. Tầng Ứng dụng (Client)

```mermaid
flowchart TB
    SB["Supabase (Auth + PostgreSQL + Realtime + Storage)"]

    subgraph Mobile["6.1. Mobile App (Android & iOS)"]
        M1["Tab Bản đồ 10 ô<br/>(Real-time)"]
        M2["Tab Phiên đang gửi<br/>(RFID + Biển số + Timer)"]
        M3["Tab Lịch sử & Thông báo<br/>(Log ra/vào)"]
    end

    subgraph UserWeb["6.2. Web Người Dùng (Public / User)"]
        U1["Bảng trạng thái 10 ô<br/>(Trống / Có xe / FULL)"]
        U2["Tra cứu nhanh<br/>(Theo Biển số / Thẻ)"]
        U3["Hướng dẫn & Bảng giá"]
    end

    subgraph AdminWeb["6.3. Web Quản Trị Viên (Admin Dashboard)"]
        A1["Giám sát 10 ô & KPI<br/>(Live Map + Bảo trì)"]
        A2["Cổng & Xử lý Fallback<br/>(Ảnh CAM + Sửa biển số + Servo)"]
        A3["Sức khỏe thiết bị<br/>(S3 / H7 / CAM / P4)"]
        A4["Quản lý thẻ RFID & Thống kê"]
    end

    SB <-->|Realtime / API| Mobile
    SB -->|Realtime / Read| UserWeb
    SB <-->|Realtime / Admin API| AdminWeb
```

### 6.1. Mobile App (Android & iOS)

*Định hướng công nghệ: React Native (Expo) hoặc Flutter (1 codebase cho cả Android & iOS), kết nối trực tiếp Supabase.*

1. **Màn hình Trang chủ — Bản đồ 10 ô đỗ (Real-time):**
   * Hiển thị trực quan 2 dãy × 5 ô (khớp đúng bố cục 2 bộ cảm biến dò line 5 IR trên sa bàn).
   * Mã màu rõ ràng: **Xanh** (Trống), **Đỏ** (Có xe), **Xám** (Bảo trì/Lỗi cảm biến).
   * Thanh tóm tắt nhanh trên cùng: `Còn trống: X / 10 chỗ` + trạng thái cổng (`Mở / Đóng`).
2. **Màn hình Xe đang gửi (Active Session):**
   * Hiển thị phiên đỗ hiện tại gắn với tài khoản/thẻ RFID: mã thẻ, biển số xe lúc vào (`plate_in`), giờ vào, đồng hồ đếm thời gian đã đỗ theo thời gian thực.
   * Cảnh báo nếu biển số lúc vào bị mờ (`UNVERIFIED`) để người dùng biết trước khi ra cổng.
3. **Màn hình Lịch sử & Thông báo:**
   * Danh sách các lượt gửi xe trước đây (ngày giờ vào/ra, thời lượng, biển số khớp).
   * Thông báo trạng thái khi xe vừa check-in/check-out thành công.

---

### 6.2. Web Người Dùng (User Web)

*Định hướng triển khai: Next.js / React deploy trên Cloudflare Pages hoặc Vercel.*

1. **Bảng trạng thái bãi đỗ công khai (Live Parking Board):**
   * Giao diện tối giản, tải nhanh, không bắt buộc đăng nhập để xem nhanh số chỗ trống (`X / 10`) và sơ đồ 10 ô theo thời gian thực.
   * Hiển thị banner `BÃI ĐÃ ĐẦY (FULL)` khi 10/10 ô có xe.
2. **Tra cứu nhanh phiên gửi xe:**
   * Ô tìm kiếm theo **biển số xe** hoặc **4 số cuối thẻ RFID** để xem xe đã vào lúc mấy giờ, đã gửi bao lâu.
3. **Thông tin hướng dẫn & Quy định bãi đỗ:**
   * Hướng dẫn quy trình quẹt thẻ + quét biển số tại cổng, sơ đồ lối vào/ra trên mô hình, khung giờ/mức phí mô phỏng.

---

### 6.3. Web Quản Trị Viên (Admin Dashboard)

*Định hướng triển khai: Next.js / React (bảo vệ bằng Supabase Auth phân quyền Admin), deploy trên Cloudflare Pages hoặc Vercel.*

1. **Tổng quan & Bản đồ 10 ô tương tác (Live Overview):**
   * Các thẻ KPI: `Chỗ trống hiện tại`, `Số lượt xe hôm nay`, `Cảnh báo đang chờ`, `Trạng thái cổng`.
   * Sơ đồ 10 ô đỗ: click vào từng ô để xem trạng thái cảm biến IR, hoặc chuyển trạng thái ô sang `Bảo trì` (khóa ô).
2. **Điều khiển Cổng & Hàng đợi Fallback (Gate & Exception Queue):**
   * Hiển thị sự kiện cổng mới nhất theo thời gian thực: **Ảnh chụp từ `ESP32-CAM*`* + **Biển số OCR** + **Mã thẻ RFID** + **Trạng thái khớp/lệch**.
   * **Hàng đợi xử lý ngoại lệ:**
     * Khi xe vào bị mờ biển số (`UNKNOWN` / `UNVERIFIED`): cho phép Admin nhìn ảnh chụp và gõ sửa lại biển số đúng vào DB.
     * Khi xe ra bị lệch biển số (`plate_out != plate_in`): hiện nút **Xác nhận mở cổng (Override)** hoặc **Từ chối**.
   * **Nút điều khiển Servo từ xa:** `Mở thanh chắn` / `Đóng thanh chắn` (gửi lệnh xuống Backend Bridge → MQTT → `ESP32-S3` → `STM32H7` → Servo).
3. **Giám sát sức khỏe thiết bị (Device Health & Telemetry):**
   * Bảng trạng thái kết nối (Online / Offline dựa trên MQTT `heartbeat` + Last Seen) của từng MCU: `ESP32-S3`, `STM32H7`, `ESP32-CAM`, `ESP32-P4`.
   * Log lỗi phần cứng (ví dụ: mất tín hiệu UART, cảm biến siêu âm kẹt, timeout camera).
4. **Quản lý Thẻ RFID & Thống kê lịch sử:**
   * CRUD danh sách thẻ RFID (cấp thẻ mới, gắn biển số mặc định, đánh dấu thẻ Master, khóa thẻ bị mất).
   * Bảng lịch sử toàn bộ phiên ra/vào (lọc theo ngày, biển số, trạng thái fallback) và biểu đồ lưu lượng xe theo khung giờ.

---

## 7. Đề xuất Cấu trúc Project (Tối ưu cho Mở rộng & Nhiều AI Code Song Song)

Để **nhiều AI Agent có thể code song song** ở các luồng khác nhau mà không xung đột file, không phụ thuộc chéo và dễ mở rộng sau này, dự án nên tổ chức theo mô hình **Contract-First Monorepo** với ranh giới module tuyệt đối:

### 7.1. Nguyên tắc thiết kế để nhiều AI chạy song song không đụng nhau

1. **Khóa cứng giao tiếp tại `contracts/` trước khi chia việc:**
   * Mọi AI không tự đoán định dạng dữ liệu của module khác. Toàn bộ chuẩn giao tiếp (UART frame, MQTT topic/payload, SQL schema, API/MCP tool schema) nằm trong `contracts/`.
   * Khi bước vào giai đoạn code song song, `contracts/` đóng vai trò **nguồn chân lý duy nhất (Single Source of Truth, Read-Only)** cho tất cả các luồng.
2. **Cách ly hoàn toàn theo thư mục sở hữu (Module Ownership):**
   * Mỗi AI chỉ được phép sửa file bên trong **1 thư mục module duy nhất** (ví dụ: AI-1 chỉ đụng `firmware/stm32h7/`, AI-2 chỉ đụng `services/mqtt-bridge/`, AI-3 chỉ đụng `apps/web-admin/`).
   * Không app nào được import trực tiếp code từ app khác; mọi logic dùng chung phải nằm trong `packages/`.
3. **Mỗi module có `MODULE.md` (hoặc `AGENT.md`) & bộ test/build độc lập:**
   * Mỗi thư mục có file cấu hình build riêng (`CMakeLists.txt`, `sdkconfig`, `package.json`, `wrangler.toml`) và lệnh kiểm tra riêng để từng AI tự verify code của mình mà không cần chạy toàn bộ hệ thống.
   * *Toolchain tầng Nhúng:* `stm32h7` dùng **CMake**; các dòng ESP dùng **ESP-IDF** (lưu ý `esp32-p4` là bản **rev 1.0** nên bắt buộc dùng **ESP-IDF v5.5**; `esp32-cam` và `esp32-s3` dùng ESP-IDF tiêu chuẩn).
4. **Giả lập phần cứng (`tools/simulators/`) để tách rời tiến độ Firmware và Software:**
   * Nhóm AI làm Backend/Web/App có thể chạy `mqtt-simulator` bắn dữ liệu giả lập chuẩn theo `contracts/mqtt-topics/` ngay từ ngày đầu, không cần chờ mạch thật hoàn thiện.

### 7.2. Cây thư mục

```text
spot-telemetry/
├── .env.example                    # Mẫu biến môi trường (MQTT_HOST, SUPABASE_URL, ...)
├── PROJECT_IDEA.md                 # Tài liệu kiến trúc tổng thể
├── turbo.json / pnpm-workspace.yaml# Quản lý monorepo cho tầng JS/TS (apps + services + packages)
│
├── contracts/                      # [READ-ONLY khi code song song] Chuẩn giao tiếp dùng chung
│   ├── uart-protocol/              # Spec khung bản tin UART (STM32H7 <-> S3 <-> CAM <-> P4)
│   ├── mqtt-topics/                # JSON Schema cho từng MQTT topic (slots, gate, heartbeat, cmd)
│   ├── database/                   # Supabase SQL migrations, RLS policies & generated TS types
│   └── mcp-tools/                  # Schema đầu vào/ra cho các tool của MCP Server
│
├── firmware/                       # Tầng Nhúng (Mỗi MCU 1 project độc lập hoàn toàn)
│   ├── stm32h7/                    # AI-1: Đọc 10 IR, siêu âm, RFID, điều khiển Servo, màn 3.5" TFT
│   ├── esp32-cam/                  # AI-2: Edge AI chụp & OCR biển số, gửi UART
│   ├── esp32-s3-gateway/           # AI-3: MQTT Gateway (Wi-Fi + MQTT .env + UART router)
│   └── esp32-p4-chatbot/           # AI-4: Embedded Chatbot (cactus + màn 2.7" MIPI + UART context)
│
├── packages/                       # Thư viện TS/JS dùng chung (chỉ export public API qua index.ts)
│   ├── shared-types/               # TypeScript types sinh từ contracts/ (Slot, Session, DeviceStatus)
│   ├── supabase-client/            # Khởi tạo Supabase client & các hook/query dùng chung
│   └── parking-utils/              # Logic dùng chung (fuzzy match biển số, format thời gian/phí)
│
├── services/                       # Tầng Backend & AI Worker (Deploy tách rời)
│   ├── mqtt-bridge/                # AI-5: Lắng nghe MQTT Server riêng <-> ghi/đọc Supabase
│   └── mcp-worker/                 # AI-6: MCP Server trên Cloudflare Worker (tham khảo mcp_worker)
│
├── apps/                           # Tầng Giao diện Client (Deploy độc lập lên Cloudflare/Vercel)
│   ├── web-user/                   # AI-7: Web Người Dùng (tra cứu 10 ô real-time, hướng dẫn)
│   ├── web-admin/                  # AI-8: Web Quản Trị (giám sát, fallback CAM, điều khiển Servo)
│   └── mobile/                     # AI-9: Mobile App Android & iOS (Expo / React Native hoặc Flutter)
│
├── tools/                          # Công cụ hỗ trợ dev & test không cần phần cứng thật
│   ├── mqtt-simulator/             # Giả lập 4 MCU bắn MQTT telemetry & nhận lệnh mở cổng
│   └── uart-mock/                  # Script Python giả lập luồng UART để test riêng từng MCU
│
└── docs/                           # Tài liệu kỹ thuật bổ sung (sơ đồ nối dây, pinout, hướng dẫn deploy)
    ├── pinout-diagram.md
    └── deployment.md
```

### 7.3. Quy trình chia luồng cho nhiều AI làm việc song song

| Giai đoạn                       | Việc cần làm                                                                                                                                                                                                                                                                | Ai thực hiện                                     |
| :------------------------------ | :-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | :----------------------------------------------- |
| **Bước 1 (Tuần tự — Chốt nền)** | Hoàn thiện toàn bộ nội dung trong `contracts/` (SQL Supabase, MQTT topic schemas, UART frame spec).                                                                                                                                                                         | Kiến trúc sư / 1 phiên chính                     |
| **Bước 2 (Song song — Core)**   | Chia thành các nhánh/agent độc lập: • Luồng 1: `firmware/stm32h7` • Luồng 2: `firmware/esp32-cam` • Luồng 3: `firmware/esp32-s3-gateway` • Luồng 4: `firmware/esp32-p4-chatbot` • Luồng 5: `services/mqtt-bridge` + `tools/mqtt-simulator` • Luồng 6: `services/mcp-worker` | 6 AI chạy song song                              |
| **Bước 3 (Song song — Client)** | Sau khi `packages/` có types từ `contracts/`: • Luồng 7: `apps/web-user` • Luồng 8: `apps/web-admin` • Luồng 9: `apps/mobile`                                                                                                                                               | 3 AI chạy song song (test bằng `mqtt-simulator`) |
| **Bước 4 (Tích hợp)**           | Ghép phần cứng thật với `mqtt-bridge`, chạy end-to-end test luồng Siêu âm → CAM → RFID → MQTT → Supabase → Web/App.                                                                                                                                                         | Tích hợp hệ thống                                |
