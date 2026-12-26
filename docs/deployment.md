# Hướng Dẫn Triển Khai (`docs/deployment.md`)

> **Cập nhật:** 2026-12-27 — khớp với cấu hình đang chạy thật (đối chiếu `SPEC.md`,
> `INTEGRATION-REPORT.md`, `docs/web-qa-report-2026-12-14.md` và mã nguồn).
> Repo: `https://github.com/CatKod/spot-telemetry.git`.

## 0. Tổng quan stack triển khai thực tế

| Thành phần | Nền tảng / địa chỉ | Vai trò | Nguồn cấu hình |
| :--- | :--- | :--- | :--- |
| Database, Auth, Realtime, Storage | **Supabase Cloud** | 5 bảng + 5 enum + RLS + publication `supabase_realtime` + bucket `plate-images` | `contracts/database/0001_schema.sql`, `0002_rls_grants.sql`, `0003_admin_demo_grants.sql` |
| Edge Function `ingest-telemetry` | **Supabase Edge Functions** | Đường telemetry **chính** từ ESP32-S3 (HTTPS POST) ghi thẳng Supabase; **không cần** `mqtt-bridge` chạy trên laptop | `supabase/functions/ingest-telemetry/index.ts` |
| MQTT Broker | `mqtt.toolhub.app` (1883 / MQTTS 8883) | `ESP32-S3` ↔ Vercel Function / MCP Worker ↔ firmware | `spot_secrets.local.h`, `.env`, Vercel/Worker env |
| Web User | **Vercel** — `https://spot-telemetry-user.vercel.app` | Bản đồ 10 ô, tra cứu biển số / RFID, Realtime | `apps/web-user/` |
| Web Admin | **Vercel** — `https://spot-telemetry-admin.vercel.app` | Giám sát, fallback queue, khóa bảo trì, điều khiển Servo qua `POST /api/gate-command` | `apps/web-admin/` + `apps/web-admin/api/gate-command.ts` |
| MCP Server | **Cloudflare Workers** — `spot-telemetry-mcp` | 5 MCP tool (Streamable HTTP `/mcp`), `control_gate_servo` publish MQTT | `services/mcp-worker/` + `wrangler.toml` |
| Mobile | **GitHub Actions** → GitHub Release | Build Android APK + iOS unsigned IPA (tag `mobile-v*` hoặc `workflow_dispatch`) | `.github/workflows/build-mobile.yml` |
| `services/mqtt-bridge` | Local / dev / test | Subscribe MQTT → Supabase; dùng khi chạy stack không có Edge Function | `.env` |

**Luồng dữ liệu hai chiều (production):**

```text
4 MCU ──UART NDJSON──> ESP32-S3 ──HTTPS (apikey)──> Supabase Edge Function ingest-telemetry ──> Supabase DB/Realtime ──> Web (Vercel) + Mobile
                          │                                                                                              │
                          └──────── MQTT broker ◄──────── Vercel Function /api/gate-command (ưu tiên) ────────────────┘
                                        ▲
                                        └── fallback: MCP Worker (Cloudflare) ── tool control_gate_servo
```

---

## 1. Database (Supabase)

1. Tạo project Supabase (mặc định region gần nhất, ví dụ `Singapore`).
2. Vào **SQL Editor**, chạy **theo thứ tự** (cả 3 file đều **idempotent**, chạy lại không lỗi):
   - `contracts/database/0001_schema.sql` — 5 bảng (`parking_slots`, `rfid_cards`, `parking_sessions`, `gate_events`, `device_status`), 5 enum, index, trigger, seed 10 ô.
   - `contracts/database/0002_rls_grants.sql` — 13 policy, 3 role (`anon`, `authenticated`, `service_role`), bucket `plate-images`, thêm 5 bảng vào publication `supabase_realtime`.
   - `contracts/database/0003_admin_demo_grants.sql` — **bắt buộc cho bản demo hiện tại**: cấp `SELECT rfid_cards` và `UPDATE parking_slots` / `parking_sessions` cho `anon` để `apps/web-admin` (chạy bằng anon key, chưa có trang login) không bị `401 permission denied` khi xem thẻ RFID / khóa bảo trì / sửa biển số.

> **Cảnh báo production:** `0003_admin_demo_grants.sql` mở quyền ghi cho `anon` có chủ đích phục vụ bảo vệ đồ án. Khi triển khai thật phải thêm **Supabase Auth** cho Admin, thu hồi các grant/policy `*_anon_demo` này và chuyển sang kiểm tra role `authenticated`.

3. Kiểm tra kết quả:

```sql
-- 5 bang, 5 enum, 13+ policy
select tablename from pg_tables where schemaname = 'public';
select typname from pg_type t join pg_namespace n on n.oid = t.typnamespace
 where n.nspname = 'public' and t.typtype = 'e';
select tablename, policyname, cmd, roles from pg_policies where schemaname = 'public';

-- realtime (ca 5 bang)
select tablename from pg_publication_tables where pubname = 'supabase_realtime';

-- storage bucket
select id, name, public from storage.buckets;
```

4. (Tùy chọn) **Storage → Buckets**: kiểm tra bucket `plate-images` đã được `0002_rls_grants.sql` tạo sẵn.

---

## 2. Supabase Edge Function `ingest-telemetry` (đường telemetry chính)

ESP32-S3 gửi trực tiếp HTTPS POST tới `https://<project-ref>.supabase.co/functions/v1/ingest-telemetry` — **thay thế hoàn toàn** `services/mqtt-bridge` trên laptop trong bản deploy production.

```powershell
# Dang nhap CLI va gan project
supabase login
supabase link --project-ref <project-ref>

# Dat secret runtime (fail-closed: thieu key -> tra 500, tu choi moi request)
supabase secrets set SUPABASE_URL=https://<project-ref>.supabase.co
supabase secrets set SUPABASE_SERVICE_ROLE_KEY=<service-role-key>
supabase secrets set SUPABASE_ANON_KEY=<anon-key>
supabase secrets set INGEST_API_KEY=<anon-hoac-publishable-key-dung-cho-firmware>

# Deploy
supabase functions deploy ingest-telemetry
```

Hợp đồng endpoint (`POST /functions/v1/ingest-telemetry`):

| Header / Body | Giá trị |
| :--- | :--- |
| `apikey` | Một trong `INGEST_API_KEY`, `SUPABASE_ANON_KEY`, `SUPABASE_SERVICE_ROLE_KEY` (khớp exact). Thiếu/sai → `401`; không cấu hình key nào → `500`. |
| `{"type":"slots","payload":{...}}` | Upsert 10 ô vào `parking_slots`. |
| `{"type":"heartbeat","payload":{...}}` | Upsert 4 node vào `device_status` (gồm `uptime_sec` từ `payload.ts` khi `< 10^9`). |
| `{"type":"gate_event","payload":{...}}` | Tự đảm bảo thẻ tồn tại trong `rfid_cards`, mở/đóng `parking_sessions` (tính phí 5.000 VĐ/giờ, tối thiểu 5.000 VĐ), ghi `gate_events`. |

**Cấu hình phía firmware** (không hardcode URL/key vào C):

```powershell
# Dien vao .env: SUPABASE_URL, INGEST_API_KEY (de trong se lay SUPABASE_ANON_KEY)
#              SPOT_WIFI_0_SSID/PASS, SPOT_WIFI_1_SSID/PASS, SPOT_WIFI_AP_PASS, MQTT_*
pnpm secrets:gen   # sinh firmware/shared/wifi_secrets.local.h + spot_secrets.local.h (bi .gitignore)
```

`spot_secrets.local.h` (tự sinh, **không sửa tay**) chứa `SPOT_CLOUD_ENABLED`, `SPOT_CLOUD_INGEST_URL`, `SPOT_CLOUD_API_KEY` dùng bởi `firmware/esp32-s3-gateway/main/port_cloud.c`. **Không bao giờ** dùng `service_role` key trong firmware — chỉ dùng anon/publishable key. Xem thêm [`docs/secrets-hygiene.md`](./secrets-hygiene.md).

---

## 3. Biến môi trường

```powershell
cp .env.example .env   # .env bi .gitignore loai, KHONG BAO GIO commit
```

Mẫu đầy đủ nằm ở [`.env.example`](../.env.example). Phân bổ theo nơi chạy:

| Nơi đặt | Biến | Dùng cho |
| :--- | :--- | :--- |
| `.env` (local) | `MQTT_URL`, `MQTT_HOST`, `MQTT_PORT`, `MQTT_USER`, `MQTT_PASS`, `MQTT_TOPIC_PREFIX` (mặc định `spot-telemetry`) | `services/mqtt-bridge`, `tools/mqtt-simulator`, các script `tools/*.mjs` |
| `.env` (local) | `SUPABASE_URL`, `SUPABASE_SERVICE_ROLE_KEY`, `SUPABASE_ANON_KEY` | `mqtt-bridge` (server-side), verify contracts |
| `.env` (local) | `VITE_SUPABASE_URL`, `VITE_SUPABASE_ANON_KEY` | `apps/web-user`, `apps/web-admin` (client-side) |
| `.env` (local) | `EXPO_PUBLIC_SUPABASE_URL`, `EXPO_PUBLIC_SUPABASE_ANON_KEY` | `apps/mobile` |
| `.env` (local) | `ADMIN_TOKEN`, `MCP_WORKER_URL` | `/api/gate-command` khi chạy dev Vite / fallback proxy |
| `.env` (local) | `SPOT_WIFI_*`, `INGEST_API_KEY`, `SIM_*` | `pnpm secrets:gen` (firmware), MQTT simulator |
| **Vercel `spot-telemetry-user`** | `VITE_SUPABASE_URL`, `VITE_SUPABASE_ANON_KEY` | Web User |
| **Vercel `spot-telemetry-admin`** | `VITE_SUPABASE_URL`, `VITE_SUPABASE_ANON_KEY` | Web Admin (client Supabase) |
| **Vercel `spot-telemetry-admin`** | `MQTT_URL`, `MQTT_USER`, `MQTT_PASS` (*encrypted*), `MQTT_TOPIC_PREFIX` | `POST /api/gate-command` publish **trực tiếp** MQTT (đường ưu tiên) |
| **Vercel `spot-telemetry-admin`** (tùy chọn) | `MCP_WORKER_URL`, `ADMIN_TOKEN` | Fallback proxy sang MCP Worker khi **không** đặt `MQTT_URL` |
| **Cloudflare Workers** (`wrangler secret put`) | `SUPABASE_URL`, `SUPABASE_SERVICE_ROLE_KEY`, `MQTT_URL` (`wss://` / `mqtts://`), `MQTT_USER`, `MQTT_PASS`, `MQTT_TOPIC_PREFIX`, `ADMIN_TOKEN` | `services/mcp-worker` |
| **GitHub Repository Secrets** | `EXPO_PUBLIC_SUPABASE_URL`, `EXPO_PUBLIC_SUPABASE_ANON_KEY` | CI build mobile (`.github/workflows/build-mobile.yml`) |
| **Supabase Function Secrets** | `SUPABASE_URL`, `SUPABASE_SERVICE_ROLE_KEY`, `SUPABASE_ANON_KEY`, `INGEST_API_KEY` | `ingest-telemetry` |

> **Quy tắc:** biến `VITE_*` bị đóng gói ra trình duyệt, `EXPO_PUBLIC_*` bị inline vào bundle mobile — **không bao giờ** đặt `SUPABASE_SERVICE_ROLE_KEY`, `ADMIN_TOKEN` hay `MQTT_PASS` vào các biến này. Kiểm tra bằng `pnpm secrets:check`.

---

## 4. MQTT Broker & API điều khiển cổng `/api/gate-command`

Broker production: `mqtt.toolhub.app`. **Chỉ `ESP32-S3` được phép nối MQTT**; 3 MCU còn lại đi qua UART NDJSON. Topic (prefix mặc định `spot-telemetry`):

| Topic | Chiều | QoS | Retain |
| :--- | :--- | :--- | :--- |
| `{prefix}/slots/state` | MCU → Server | 1 | true |
| `{prefix}/gate/event` | MCU → Server | 1 | false |
| `{prefix}/gate/command` | Server → MCU | 1 | false |
| `{prefix}/devices/heartbeat` | MCU → Server | 0 | true |

`apps/web-admin` **không** publish trực tiếp từ trình duyệt mà gọi `POST /api/gate-command`. Handler production nằm ở [`apps/web-admin/api/gate-command.ts`](../apps/web-admin/api/gate-command.ts) — **self-contained** (không import `.ts` ngoài thư mục `api/`, tránh `ERR_MODULE_NOT_FOUND` trên Node ESM của Vercel). Luồng xử lý:

1. **Ưu tiên (đường đang dùng trên Vercel):** nếu có `MQTT_URL`, publish `OPEN_SERVO` / `CLOSE_SERVO` / `OVERRIDE_ALLOW` thẳng tới `{prefix}/gate/command` (QoS 1) → ESP32-S3 → UART → STM32H7 Servo.
2. **Fallback:** nếu không có `MQTT_URL`, proxy JSON-RPC `tools/call` tới `${MCP_WORKER_URL}/mcp` (tool `control_gate_servo`, kèm `Authorization: Bearer <ADMIN_TOKEN>`).

Payload trả về: `{ "accepted": true, "reason": null, "command_id": "…", "published_at": "…" }`.

| HTTP | Ý nghĩa |
| :--- | :--- |
| `200` | Đã chấp nhận và publish lệnh xuống firmware |
| `400` | Body sai (thiếu `action`, `OVERRIDE_ALLOW` thiếu `session_id`) |
| `405` | Method không phải `POST` |
| `502` | Không gửi được MQTT / Worker từ chối / chưa cấu hình biến |

**Ba môi trường phục vụ route này:**

| Môi trường | File phục vụ | Biến cần set |
| :--- | :--- | :--- |
| **Vercel (production hiện tại)** | `apps/web-admin/api/gate-command.ts` (Vercel Serverless Function) | `MQTT_URL`, `MQTT_USER`, `MQTT_PASS`, `MQTT_TOPIC_PREFIX`; tùy chọn `MCP_WORKER_URL`, `ADMIN_TOKEN` |
| Cloudflare Pages (tùy chọn) | `apps/web-admin/functions/api/gate-command.ts` → dùng chung `handleGateCommand` trong `src/server/gate-command.ts` | `MCP_WORKER_URL`, `ADMIN_TOKEN` |
| Dev local (Vite) | middleware `configureServer` trong `apps/web-admin/vite.config.ts` → `src/server/gate-command.ts` | `MCP_WORKER_URL`, `ADMIN_TOKEN` đặt trong shell trước khi `pnpm web:admin` |

---

## 5. MCP Server (`services/mcp-worker` — Cloudflare Workers)

Worker expose 5 tool (`get_parking_status`, `get_active_sessions`, `get_gate_events`, `get_device_health`, `control_gate_servo`) qua HTTP Streamable `/mcp`. Cấu hình trong [`services/mcp-worker/wrangler.toml`](../services/mcp-worker/wrangler.toml) (`compatibility_date = "2025-11-01"`, `nodejs_compat`, `observability.enabled = true`).

```powershell
cd services/mcp-worker
wrangler secret put SUPABASE_URL
wrangler secret put SUPABASE_SERVICE_ROLE_KEY
wrangler secret put MQTT_URL              # uu tien wss://broker:8084/mqtt tren Workers
wrangler secret put MQTT_USER             # tuy chon
wrangler secret put MQTT_PASS             # tuy chon
wrangler secret put MQTT_TOPIC_PREFIX     # mac dinh spot-telemetry
wrangler secret put ADMIN_TOKEN           # nen dat khi production; trong = dev mode
pnpm deploy                               # = wrangler deploy
```

> Worker chạy edge runtime: dùng `fetch`/REST tới Supabase, **không** dùng Node-only SDK; `control_gate_servo` tự tạo MQTT client theo từng request để publish lệnh.

---

## 6. Web User & Web Admin (Vercel)

Production: `spot-telemetry-user.vercel.app` và `spot-telemetry-admin.vercel.app`.

Trên Vercel, tạo 2 project từ cùng repo với cấu hình:

| Project | Root Directory | Install Command | Build Command | Output Directory |
| :--- | :--- | :--- | :--- | :--- |
| `spot-telemetry-user` | `apps/web-user` | `pnpm install` | `pnpm build` | `dist` |
| `spot-telemetry-admin` | `apps/web-admin` | `pnpm install` | `pnpm build` | `dist` |

- Vercel tự nhận diện `apps/web-admin/api/gate-command.ts` thành Serverless Function khi Root Directory = `apps/web-admin`. **Giữ file này self-contained** — không import `../src/...` hay đuôi `.ts` bên ngoài `api/`.
- Điền biến môi trường theo bảng ở mục 3 (`MQTT_PASS` để chế độ *Encrypted*), sau đó **Redeploy**.
- Nếu chọn **Cloudflare Pages** thay Vercel: build `pnpm build`, output `dist`, và `apps/web-admin/functions/api/gate-command.ts` sẽ được Pages Functions map sang `/api/gate-command` (khi đó cần `MCP_WORKER_URL` + `ADMIN_TOKEN`).

### Realtime & fallback

`0002_rls_grants.sql` đã đưa cả 5 bảng vào `supabase_realtime`. Cả 3 app subscribe qua `@spot-telemetry/supabase-client/realtime`:

- `apps/web-user` — `parking_slots`, `parking_sessions`, `gate_events`
- `apps/web-admin` — 4 bảng + `device_status`
- `apps/mobile` — `parking_slots`, `parking_sessions`, `gate_events`

Polling (10–15 giây) **vẫn chạy song song** làm fallback khi WebSocket bị chặn (proxy, mạng di động).

---

## 7. Mobile (`apps/mobile`)

**CI tự động** — [`.github/workflows/build-mobile.yml`](../.github/workflows/build-mobile.yml):

- Trigger: push tag `mobile-v*` hoặc `workflow_dispatch` (chọn `all` / `android` / `ios`).
- Cần GitHub Repository Secrets: `EXPO_PUBLIC_SUPABASE_URL`, `EXPO_PUBLIC_SUPABASE_ANON_KEY`.
- Kết quả: `spot-telemetry-android.apk`, `spot-telemetry-ios-unsigned.ipa` đính kèm GitHub Release (prerelease).
- iOS IPA **unsigned** → sideload bằng Sideloadly / AltStore với Apple ID miễn phí.

Build local / Expo EAS:

```powershell
pnpm mobile
cd apps/mobile
npx expo prebuild --platform android --clean
npx eas build --platform android --profile preview
```

---

## 8. Chạy local & nạp firmware (không bắt buộc cho deploy production)

```powershell
pnpm install
cp .env.example .env        # dien cac bien can thiet
pnpm secrets:gen            # sinh header Wi-Fi / MQTT / Edge Function cho firmware

pnpm sim:mqtt               # gia lap ESP32-S3 bắn MQTT (test bridge)
pnpm bridge                 # MQTT -> Supabase (chi can khi khong dung Edge Function)
pnpm web:user               # dev web-user
pnpm web:admin              # dev web-admin (co /api/gate-command qua Vite middleware)
pnpm mobile                 # Expo dev server
```

Xem chi tiết mô phỏng không cần phần cứng tại [`docs/development-without-hardware.md`](./development-without-hardware.md).

**Nạp firmware** (chi tiết tại [`INTEGRATION-REPORT.md`](../INTEGRATION-REPORT.md) §2 và §5):

| Thiết bị | Cách nạp |
| :--- | :--- |
| `ESP32-CAM` | **CHỈ Wi-Fi OTA**: `curl.exe -X POST --data-binary "@firmware\esp32-cam\build\esp32-cam.bin" http://spot-cam.local/ota` (hoặc `http://192.168.4.1/ota` khi SoftAP). **Không** dùng `idf.py flash`. Verify: `pnpm cam:check`. |
| `ESP32-S3` | `idf.py -p <COM> flash` |
| `ESP32-P4` | `idf.py -p <COM> app-flash` (giữ nguyên partition `model` chứa Needle2) |
| `STM32H7` | ST-Link / CubeProgrammer: `STM32_Programmer_CLI -c port=SWD -w stm32h7.elf -v -rst` |

---

## 9. Kiểm thử sau deploy

```powershell
pnpm check            # secrets:check + typecheck + test + contracts:check + test:integration
pnpm test:firmware    # 406 assertion C tren host GCC
pnpm uart:mock        # 5 kich ban UART NDJSON
pnpm build            # web-user + web-admin + mobile web export
pnpm cam:check        # 19 assertion tren ESP32-CAM that (/health, /logs, /ocr, /ota)
```

Đối chiếu thực tế đã kiểm chứng: [`docs/web-qa-report-2026-12-14.md`](./web-qa-report-2026-12-14.md) (PASS 100% trên cả 2 trang Vercel: 36/36 request `200` cho User Web, 50/50 `200/204` cho Admin Web, 0 console error) và [`INTEGRATION-REPORT.md`](../INTEGRATION-REPORT.md) (5/5 luồng HIL PASS trên 4 MCU thật).

---

## Phụ lục: Sinh lại TypeScript types khi schema đổi

```powershell
npx supabase gen types typescript --project-id <project-ref> --schema public > contracts/database/types.ts
pnpm contracts:check
pnpm typecheck
```

> `contracts/` là nguồn chân lý duy nhất và **read-only** khi code song song; mọi đổi schema phải thống nhất trước rồi cập nhật cả SQL + `types.ts` + verify.
