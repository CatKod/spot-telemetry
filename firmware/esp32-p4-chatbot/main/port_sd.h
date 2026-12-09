/**
 * @file port_sd.h
 * @brief Thẻ MicroSD trên JC-ESP32P4-M3-DEV (SDMMC Slot 0, 4-bit).
 *
 * Dùng để chứa file model LLM (xem `.work/research-p4-llm-deep.md`):
 * trọng số nằm trên thẻ, nạp một lần vào PSRAM lúc khởi động. Stream từng
 * token từ thẻ quá chậm (SDIO 4-bit thực tế 2.5–10 MB/s → dưới 1 tok/s),
 * nên thẻ chỉ là kho lạnh, không phải nơi đọc lúc suy luận.
 *
 * Chân và nguồn LẤY NGUYÊN từ BSP hãng, không suy đoán:
 *   `1-Demo/IDF-DEMO/NoDisplay/common_components/espressif__esp32_p4_function_ev_board/`
 *     - `include/bsp/esp32_p4_function_ev_board.h` : BSP_SD_D0..D3, CMD, CLK
 *     - `esp32_p4_function_ev_board.c`             : LDO channel 4 + Slot 0 + 40 MHz
 *
 * LƯU Ý BẮT BUỘC: phải bật LDO channel 4 trước khi mount. Thiếu bước này thì
 * khe thẻ không có điện và `esp_vfs_fat_sdmmc_mount` luôn trả ESP_ERR_TIMEOUT
 * dù chân GPIO đúng — lỗi rất dễ bị hiểu nhầm thành sai sơ đồ chân.
 */
#ifndef PORT_SD_H
#define PORT_SD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Điểm mount mặc định. */
#define P4_SD_MOUNT_POINT "/sdcard"

/**
 * Mount thẻ SD.
 *
 * Thử 4-bit trước, tự lùi về 1-bit nếu thẻ hoặc đế không chịu 4-bit (dây D1..D3
 * hở hoặc thẻ cũ). Lùi bước này quan trọng: 1-bit vẫn đọc được model, chỉ chậm
 * hơn — thà chậm còn hơn không mount được.
 *
 * @param format_if_mount_failed true để định dạng khi mount hỏng (chỉ dùng cho
 *        thẻ nháp; false ở production để không xoá dữ liệu người dùng).
 * @return true nếu đã mount.
 */
bool p4_sd_mount(bool format_if_mount_failed);

/** Unmount. An toàn khi gọi lúc chưa mount. */
void p4_sd_unmount(void);

/** Đã mount chưa. */
bool p4_sd_is_mounted(void);

/**
 * Đo tốc độ đọc tuần tự một file (dùng để trả lời "SD này đọc được bao nhiêu
 * MB/s"). Trả số byte đã đọc, hoặc -1 nếu lỗi. `out_mbps` được ghi tốc độ.
 */
long p4_sd_bench_read(const char *path, size_t chunk_bytes, double *out_mbps);

/**
 * In thông tin thẻ (loại, dung lượng, tốc độ bus) ra log. Dùng sau khi mount
 * để biết thẻ thật sự đang chạy ở chế độ nào.
 */
void p4_sd_print_info(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_SD_H */
