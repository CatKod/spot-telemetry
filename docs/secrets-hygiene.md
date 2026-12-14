# Quản lý secret trong repo này

Repo là **PUBLIC**. Mọi thứ commit lên là vĩnh viễn: `git log` giữ nó, fork giữ
nó, và GitHub cache nó. Xoá ở commit sau **không** lấy lại được.

## Nguyên tắc: một nguồn sự thật

```
                    .env  (gốc repo, bị .gitignore loại)
                      │
        ┌─────────────┼─────────────┐
        │             │             │
  backend        firmware      Edge Function
 (dotenv)   gen-firmware-     (Supabase
             secrets.mjs       runtime env)
                      │
        ┌─────────────┴─────────────┐
        │                           │
 wifi_secrets.local.h      spot_secrets.local.h
   (bị ignore)                (bị ignore)
```

- **`.env`** là nơi duy nhất gõ giá trị thật.
- **`.env.example`** là bản mẫu, **được commit**, mọi giá trị rỗng.
- **`tools/gen-firmware-secrets.mjs`** đọc `.env` và sinh hai header C. Hook
  CMake của cả `esp32-s3-gateway` và `esp32-cam` gọi nó trước mỗi lần build.
- **Supabase Edge Functions** đọc `Deno.env.get(...)` — đặt bằng
  `supabase secrets set`.

Không có file nào trong chuỗi trên (trừ `.env.example`) được commit.

## Thêm một secret mới

1. Thêm khoá vào `.env.example` với giá trị **rỗng** + comment giải thích.
2. Thêm khoá đó vào `.env` với giá trị thật.
3. Nếu firmware cần: thêm biến vào `tools/gen-firmware-secrets.mjs` (phần
   `pick(...)` và template) và vào `firmware/shared/spot_secrets.example.h`.
4. Nếu Edge Function cần: `Deno.env.get("TEN_BIEN")` + `supabase secrets set`.
5. Chạy `pnpm secrets:check` — phải xanh.

## Guard tự động

`tools/check-no-secrets.mjs` quét **mọi file được git track** và báo lỗi khi
thấy:

| Mẫu | Ví dụ nhận dạng |
| :--- | :--- |
| Supabase key | `sb_publishable_…`, `sb_secret_…` |
| Supabase JWT | `eyJ…eyJ…` |
| OpenAI / Anthropic | `sk-…`, `sk-ant-…`, `sk-proj-…` |
| Groq | `gsk_…` |
| Google | `AIza…` |
| GitHub | `ghp_…`, `gho_…`, `ghs_…` |
| Stripe | `sk_live_…`, `rk_test_…` |
| PEM private key | `-----BEGIN … PRIVATE KEY-----` |
| Gán trực tiếp | `api_key = "…"`, `password: "…"` |

Nó chạy trong `pnpm check` (`pnpm secrets:check`), và chạy được riêng:

```powershell
pnpm secrets:check                   # quét cả cây làm việc
node tools/check-no-secrets.mjs --staged   # chỉ quét index (dùng cho pre-commit)
```

File tài liệu (`docs/**`, `*.md`) và file mẫu (`*.example.h`, `.env.example`)
được miễn trừ — chúng phải nhắc được **tên** biến. Khi một chuỗi đúng là ví dụ
chứ không phải secret thật, thêm comment `allow-secret` trên cùng dòng.

Guard **không in giá trị** secret ra stdout — chỉ đường dẫn, số dòng và loại.
Log của CI trên repo public cũng là một kênh rò rỉ.

## Khi đã lỡ commit

Xoá ở commit mới là **chưa đủ**. Thứ tự bắt buộc:

1. **Rotate key trước tiên.** Vào dashboard nhà cung cấp, thu hồi key cũ, phát
   key mới. Key cũ đã bị clone — nó vĩnh viễn không còn là bí mật.
2. Đặt key mới vào `.env`, chạy `pnpm secrets:gen`.
3. (Tuỳ chọn) Viết lại lịch sử bằng `git filter-repo --path <file> --invert-paths`
   hoặc `git filter-repo --replace-text`. Chỉ làm khi repo chưa có nhiều fork và
   đã thông báo cho mọi người — viết lại lịch sử làm hỏng mọi clone hiện có.
4. Kiểm tra: `git log --all -S '<chuoi secret>' --oneline` phải rỗng.

## Bẫy đã gặp thật

- **Key dán thẳng vào file nguồn.** Một API key Supabase từng nằm trong
  `firmware/esp32-s3-gateway/main/port_cloud.c` và trong
  `supabase/functions/ingest-telemetry/index.ts`. Cả hai đều tracked. Đã xử lý ở
  commit `5a3adcb`, nhưng key đó **vẫn nằm trong lịch sử** — xem mục trên.
- **Mật khẩu Wi-Fi trong `sdkconfig.defaults` / `Kconfig.projbuild`.** Cả hai
  file đó đều được commit dù `sdkconfig` thật đã bị ignore. Mặc định phải rỗng.
- **Chuỗi `*/` trong banner comment sinh ra.** `firmware/**/*.local.h` viết
  nguyên văn trong một comment C sẽ **đóng comment** tại `*/` và làm vỡ build.
  Generator hiện tránh viết nguyên mẫu glob đó.
- **Test dùng mật khẩu thật.** `test_wifi_select.c` từng dùng đúng password Wi-Fi
  của phòng demo làm "chuỗi 15 ký tự hợp lệ". Test chỉ cần độ dài — dùng chuỗi
  giả.

## Edge Function: fail-closed

`ingest-telemetry` từ chối **mọi** request nếu không cấu hình được key nào
(trả `500`), thay vì cho qua. Endpoint này ghi vào `parking_sessions` /
`gate_events` bằng service_role key; "hở mở" ở đây là hở đường ghi dữ liệu
nghiệp vụ. Bản đầu viết `validKeys.length > 0 && …` — một lần deploy quên đặt
`INGEST_API_KEY` là mở toang, và không có gì báo.
