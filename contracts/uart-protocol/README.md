# UART Protocol Contract (4 MCUs)

Giao tiep giua 4 MCU su dung **NDJSON** (Newline-Delimited JSON, ket thuc bang `\n`) o toc do mac dinh `115200 bps` de de debug tren ca STM32 va ESP32.

> **Moi frame deu phai la mot dong JSON.** Khong co line break ben trong chuoi JSON (dung `\n` escape neu can).

## Do phan tan giao thuc

| Nhanh | Topic | Schema |
| :--- | :--- | :--- |
| `STM32H7` → `ESP32-S3` | UART3 | [`h7-to-s3.schema.json`](./h7-to-s3.schema.json) |
| `ESP32-S3` → `STM32H7` | UART3 | [`s3-to-h7.schema.json`](./s3-to-h7.schema.json) |
| `ESP32-S3` ↔ `ESP32-CAM` | UART1 | [`s3-cam.schema.json`](./s3-cam.schema.json) |
| `ESP32-S3` ↔ `ESP32-P4` | UART2 | [`s3-p4.schema.json`](./s3-p4.schema.json) |

## 1. STM32H7 ↔ ESP32-S3

**STM32H7 → ESP32-S3 (Cap nhat 10 o IR):**
```json
{"type":"slots","mask":"1010011000","free":6}
```

**STM32H7 → ESP32-S3 (Sieu am phat hien xe tai cong):**
```json
{"type":"gate_trigger","present":true,"distance_cm":45}
```

**STM32H7 → ESP32-S3 (Quet the RFID):**
```json
{"type":"rfid","uid":"A1B2C3D4","dir":"IN"}
```

**STM32H7 → ESP32-S3 (Bao congs, gui moi 10–15s):**
```json
{"type":"heartbeat","uptime_sec":3600,"err":null}
```

**ESP32-S3 → STM32H7 (Dieu khien Servo & man 3.5" TFT):**
```json
{"type":"cmd","servo":"OPEN","tft_msg":"WELCOME 51A-12345","tft_color":"GREEN","hold_ms":5000,"cmd_id":"cmd_0001"}
```

> `servo` gia tri: `OPEN` · `CLOSE` · `HOLD`.
> `hold_ms` dung cho **chong kep**: giu barrier mo cho den khi sieu am het vat can + 1–2 giay.

## 2. ESP32-S3 ↔ ESP32-CAM

**ESP32-S3 → ESP32-CAM (Yeu cau chup & OCR khi sieu am bao co xe):**
```json
{"type":"capture","req_id":"req_001","flash":false}
```

**ESP32-CAM → ESP32-S3 (Tra ket qua bien so):**
```json
{"type":"ocr_result","req_id":"req_001","plate":"51A12345","conf":0.91}
```

**ESP32-CAM → ESP32-S3 (Bao loi):**
```json
{"type":"ocr_error","req_id":"req_001","error":"ocr_low_confidence","timeout":false}
```

> `req_id` phai duy nhat va CAM **echo lai** trong moi cau tra loi — S3 dung no de khop phong vie.

## 3. ESP32-S3 ↔ ESP32-P4 (Chatbot `cactus`)

**ESP32-S3 → ESP32-P4 (Context Injection — cap nhat so lieu thuc te):**
```json
{"type":"ctx","free":4,"occupied":[1,2,3,5,6,7],"gate":"CLOSED","ts":1702000000}
```

**ESP32-P4 → ESP32-S3 (Tool Routing khi chatbot can du lieu dong):**
```json
{"type":"tool_req","tool":"GET_SLOTS","arg":null,"req_id":"t_001"}
```

**ESP32-S3 → ESP32-P4 (Ket qua tool):**
```json
{"type":"tool_res","req_id":"t_001","ok":true,"data":{"free":4}}
```

## 4. Quy tac chung

1. **Moi frame = 1 dong JSON** ket thuc bang `\n` (LF). Khong dung `\r\n`.
2. **Khong co field `type` thi khong parse duoc** — `type` bat buoc o moi frame.
3. **`uid` luon hex** (`A-F0-9`), so sanh **case-insensitive**. `MASTER001` (the Master) la truong hop dac biet, van giu dang hex string de tranh mau.
4. **Mat dien cam bien sieu am** hoac mat `ECHO` → `gate_trigger` phai gui `present: false` de S3 dung lenh cho CAM.
5. **Khong gui `capture` lien tuc** — chi mot `capture` cho mot `gate_trigger` co `present:true`.
6. **P4 khong duoc goi Supabase truc tiep.** Moi du lieu P4 can deu di qua S3 (`tool_req` / `tool_res` hoac `ctx`).

## 5. Che do fallback

| Tinh huong | Hanh vi |
| :--- | :--- |
| CAM timeout / OCR that bai | `ocr_error` → gate van mo bang RFID, `plate_verified=false`, canh bao len Web Admin |
| CAM doc sai 1 ky tu | `isPlateFuzzyMatch` (Levenshtein ≤ 1) chiu duoc, van mo gate tu dong |
| CAM doc sai nhieu ky tu / lech hoan toan | Gate **KHONG** tu dong mo, hien canh bao tren TFT + Web Admin, admin can Override hoac quet the Master |
| The RFID khong ton tai trong DB | Khong mo gate, ghi `gate_events` voi `rfid_uid` rong, admin xu ly sau |
| Bai da day (10/10) | Gate **KHONG** mo cho xe vao, `action_taken = DENIED_FULL` |
