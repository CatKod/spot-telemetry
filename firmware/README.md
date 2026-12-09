# Firmware `spot-telemetry` — 4 node, build thật

Bốn node viết firmware:

| Thư mục | Node | Vai tro |
| :--- | :--- | :--- |
| `stm32h7/` | STM32H7 | Doc 10 bo dò line IR, cam bien sieu am HC-SR04, the RFID RC522; dieu khien servo barrier + TFT 3.5"; gui frame NDJSON cho ESP32-S3 qua USART1 (`PA9`/`PA10`). |
| `esp32-s3-gateway/` | ESP32-S3 | MQTT Gateway trung tam. 3 UART (UART0↔H7, UART1↔CAM, UART2↔P4), MQTT client, quyet dinh mo/deny cong, phat `gate/event` + `slots/state` + `devices/heartbeat`. |
| `esp32-cam/` | ESP32-CAM | Chup anh + OCR bien so, tra `ocr_result` / `ocr_error` cho S3. OCR engine hien la stub co y thuc (xem MODULE.md). |
| `esp32-p4-chatbot/` | ESP32-P4 | Chatbot offline bang luat (khong LLM — `cactus` khong co build cho ESP32). Nhan `ctx` tu S3, goi tool qua `tool_req`/`tool_res`. |

## Kien truc trong repo nay

```
firmware/
├── stm32h7/Core/Inc/       header logic thuan C (parking_core.h, uart_ndjson.h)
├── stm32h7/Core/Src/       logic thuan C (parking_core.c, uart_ndjson.c)
├── esp32-s3-gateway/main/  logic thuan C (gateway_core)
├── esp32-cam/main/         logic thuan C (cam_core)
├── esp32-p4-chatbot/main/  logic thuan C (chatbot_core)
├── esp32-s3-gateway/main/uart_ndjson.*  (ban sao cho firmware S3)
└── test/                  unit test host cho CAM + P4
```

**Tach `core/` (logic) va `port/` (HAL)** la chu dich:
`core/` khong include mot header nao cua STM32 hay ESP-IDF, nen chay
unit test ngay tren may dev. Phan I/O that nam o `port/` / `*_link` /
`app`, da viet xong cho ca 4 node (xem bang trạng thái bên dưới).
**Chua chay tren silicon lan nao** — moi thu moi la build + test host.

## Chay unit test (khong can board)

```bash
pnpm test:firmware
# hoac
node tools/test-firmware.mjs
```

Ket qua hien tai:

| Suite | Test |
| :--- | ---: |
| `stm32h7_core` | 86 |
| `esp32_s3_gateway` | 58 |
| `esp32_p4_chat` | 93 |
| `esp32_cam_p4` | 47 |

Bien moi truong: `CC` de doi compiler (`gcc` mac dinh). Script can `gcc` hoac
`clang` co san. Tren Windows, `gcc` thuong khong nam san trong `PATH` — khi do
chay `CC="C:\msys64\mingw64\bin\gcc.exe" pnpm test:firmware` (hoac them thu muc
`bin` cua MinGW vao `PATH`). Neu thieu compiler, script bao ro
`khong tim thay compiler` thay vi chi noi `build error`.

## Kiem tra contract

Moi frame NDJSON sinh ra deu dung shape trong `contracts/uart-protocol/`.
Kiem tra nhanh:

```bash
python tools/uart-mock/uart_mock.py --all-pairs --scenario normal
```

Script nay chay 5 kich ban (`normal`, `full`, `mismatch`, `camera_timeout`,
`no_vehicle`) va validate moi frame bang JSON Schema that tu `contracts/`.

## Phan CANH PHAN CUNG — xac minh khi co board

Moi muc duoi day **chua duoc chay tren phan cung that**. Khi co board, chay
theo checklist `docs/hardware-bringup-checklist.md`.

### 1. STM32H7

- [ ] Cross-compile bang `arm-none-eabi-gcc` + CMake (ARM GCC 13+, `cmake` + `ninja`).
      Toolchain: `D:\ST\STM32CubeCLT_1.22.0\GNU-tools-for-STM32\bin`. Build da PASS (`cmake --build --preset Debug` -> 70 660 B text / 6 856 B bss).
- [ ] `flash` + `reset` board, doc log qua USB-UART (115200, 8N1).
- [ ] Doc 10 kenhah IR (`PG14 PG12 PG10 PD7 PD5` cho o 1..5, `PG15 PG13 PG11 PG9 PD6` cho o 6..10) voi bo dong line that:
      - [ ] Dat xe vao o 1 -> `mask` phai co bit 0 = `'1'`.
      - [ ] Dat xe vao o 10 -> bit 9 = `'1'`.
      - [ ] `free` phai bang so bit `'0'`.
- [ ] HC-SR04: do khoang cach `distance_cm` bang that (dung thuoc ke 30 cm,
      60 cm, 100 cm) va so sanh gia tri bao cao.
- [ ] RC522: quet the that -> `uid` phai la hex 4–16 ky tu, khop `rfid_cards`
      trong DB (`A1B2C3D4`, `B2C3D4E5`, `DEADBEEF`).
- [ ] Servo barrier: lenh `servo: OPEN` / `CLOSE` phai mo/dong that; kiem tra
      `hold_ms` co giu barrier mo du lieu chong kep.
- [ ] TFT 3.5": hien thi `tft_msg` + `tft_color` dung voi lenh nhan tu S3.
- [ ] USART1 voi S3: khong co frame nao sai (bo qua CRC — NDJSON khong co CRC).

### 2. ESP32-S3 (Gateway)

- [ ] Build voi ESP-IDF, nạp qua USB Serial/JTAG
      (`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`).
- [ ] Kết nối MQTT broker that (khac port local), xac nhan:
      - [ ] `spot-telemetry/slots/state` (retain, QoS 1) — payload 10 o, `free_count` khop.
      - [ ] `spot-telemetry/gate/event` — `rfid_uid` hex hoac `""`, `action_taken`
            thuoc enum `OPENED_AUTO | OPENED_ADMIN | DENIED_FULL | DENIED_MISMATCH`.
      - [ ] `spot-telemetry/devices/heartbeat` — 4 node, `gateway_rssi` hop le.
- [ ] Subscribe `spot-telemetry/gate/command`:
      - [ ] `OPEN_SERVO` / `CLOSE_SERVO` / `OVERRIDE_ALLOW` deu den dung USART1 cua H7.
- [ ] 3 UART khong chay nham nhau (UART0↔H7, UART1↔CAM, UART2↔P4) — phai kiem tra
      bang logic tuong doi, vi 2 loi se ra cung mot frame.
- [ ] Cong MQTT that (TLS) — hien tai chi chay chua co TLS.

### 3. ESP32-CAM

- [ ] Chup anh that va doc bien so that (in ra giay, chup ngoai).
- [ ] Do chinh xac OCR: `conf` phai phan bi duoc > 0.6 va < 0.6 tren anh that.
- [ ] Upload anh len Supabase Storage bucket `plate-images` -> `image_url` trong
      `gate_event` phai tro toi file that.
- [ ] Timeout: ngat camera khi dang xu ly -> phai gui `ocr_error` voi
      `timeout: true` trong `CAM_TIMEOUT_MS`.
- [ ] `req_id` echo dung trong moi cau tra loi (khop `req_id` S3 gui).

### 4. ESP32-P4

- [ ] `ctx` tu S3 duoc cap nhat dung — hoi "con may cho trong?" va kiem tra so o
      khop thuc te voi `free` trong frame.
- [ ] Hoi "xe cua toi 51A12345 dau roi" -> P4 phai gui `tool_req GET_SESSION` len
      S3 va nhan `tool_res` -> cau tra loi co so o.
- [ ] Hoi "mo cong giup toi" -> P4 phai **tu choi** (chatbot khong dieu khien cong).
- [ ] P4 **khong** duoc goi Supabase truc tiep (kiem tra bang cach tat
      internet rieng cho P4).
- [ ] Xac nhan `sdkconfig` co `CONFIG_ESP32P4_REV_MIN_FULL=100` (rev 1.0) — neu la
      `301` thi firmware se tu choi boot tren board rev 1.0.

### 5. End-to-end (Bucoc 4)

- [ ] Xe that quet the -> CAM chup -> S3 quyet dinh -> servo mo -> DB co session
      `ACTIVE` -> Web Admin hien thi dung.
- [ ] Bai day 10/10 -> cong khong mo cho xe vao, `gate_events.action_taken = 'DENIED_FULL'`.
- [ ] Lech bien so > 1 ky tu -> cong khong mo, session `ALERT_MISMATCH`,
      hang doi fallback tren Web Admin.
- [ ] The Master -> cong mo du bai day.

## Viec con lai

1. ~~Viet `port/` cho STM32H7~~ — **da xong**: `slot_io`, `ultrasonic`, `rc522`, `servo`, `tft_st7796`, `uart_link`, `app`.
2. ~~Build system STM32H7~~ — **da xong**: `CMakeLists.txt` + `CMakePresets.json`, build ra `.elf` 70 660 B text.
3. **MQTT TLS + WiFi** tren S3.
4. **OCR that tren ESP32-CAM** — chua co engine nao cho ESP32 classic; hien
   `cam_port_ocr_read` tra false va sinh `ocr_error` (fallback RFID).
5. **~~Model `cactus` cho P4~~** — da kiem chung va loai bo: `cactus` khong phat
   hanh build cho ESP32/Xtensa/riscv32. P4 dung chatbot luat. Chi tiet:
   `firmware/esp32-p4-chatbot/MODULE.md`.
6. ~~**Man hinh MIPI-DSI**~~ — **xong**: `main/mipi_dsi_lcd_example_main.c`
   (ST7701S 480x640 RGB888, 1 lane 500 Mbps, DPI 16 MHz, LVGL 9.2.2) + UI sinh
   boi EEZ Studio (`ui/src/ui/`) dieu khien qua `main/chatbot_ui.c`. **Da nap
   len board, man hinh hien thi dung.** Binary hien tai 612 320 B (ban dung lai
   thuan tuy la 565 824 B, khop tung byte voi `mipi_dsi_panel.bin`).
   **Con lai: cam ung chua lam** — chua xac dinh duoc IC va ban do chan I2C,
   nen o nhap lieu + nut Gui chua nhan cham duoc.
