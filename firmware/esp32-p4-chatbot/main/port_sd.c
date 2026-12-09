/**
 * @file port_sd.c
 * @brief Mount thẻ MicroSD (SDMMC Slot 0) và đo tốc độ đọc.
 *
 * Chân LẤY NGUYÊN từ BSP hãng:
 *   `1-Demo/IDF-DEMO/NoDisplay/common_components/espressif__esp32_p4_function_ev_board/`
 *     include/bsp/esp32_p4_function_ev_board.h:
 *        BSP_SD_D0=39, D1=40, D2=41, D3=42, CMD=44, CLK=43
 *     esp32_p4_function_ev_board.c:
 *        host.slot = SDMMC_HOST_SLOT_0; max_freq = SDMMC_FREQ_HIGHSPEED;
 *        sd_pwr_ctrl_ldo_config_t { .ldo_chan_id = 4 }
 *
 * Vì sao không truyền chân vào `sdmmc_slot_config_t`: Slot 0 dùng IO MUX cố
 * định của ESP32-P4, nên để trống `clk`/`cmd`/`d0..d3` là cách đúng — truyền
 * số vào cũng bị bỏ qua, còn vô tình truyền sai chân của Slot 1 thì mount hỏng.
 * Các hằng số BSP_SD_* ở trên chỉ dùng để LOG ra cho người đọc biết board nối
 * đi đâu; firmware không tự cấu hình chúng.
 *
 * LƯU Ý QUAN TRỌNG (đã gặp khi làm): thiếu LDO channel 4 thì khe thẻ không có
 * điện và mount luôn trả ESP_ERR_TIMEOUT dù chân đúng. Lỗi này rất dễ bị hiểu
 * nhầm thành "sai sơ đồ chân" và dẫn tới sửa nhầm chỗ.
 */

#include "port_sd.h"

#include <stdio.h>
#include <string.h>

#include "driver/sdmmc_host.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "sd_pwr_ctrl_by_on_chip_ldo.h"
#include "sdmmc_cmd.h"

static const char *TAG = "p4_sd";

/* Chân theo BSP hãng — chỉ để log. Slot 0 tự dùng IO MUX cố định. */
#define P4_SD_D0 39
#define P4_SD_D1 40
#define P4_SD_D2 41
#define P4_SD_D3 42
#define P4_SD_CMD 44
#define P4_SD_CLK 43

/* VDD_IO_5 của khe thẻ do LDO nội kênh 4 cấp (BSP hãng). */
#define P4_SD_LDO_CHAN 4

static sdmmc_card_t *s_card;
static sd_pwr_ctrl_handle_t s_pwr_ctrl;

static esp_err_t mount_with_width(int width, bool format_if_fail) {
    const esp_vfs_fat_sdmmc_mount_config_t mount_cfg = {
        .format_if_mount_failed = format_if_fail,
        .max_files = 5,
        .allocation_unit_size = 64 * 1024,
    };

    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot = SDMMC_HOST_SLOT_0;
    host.max_freq_khz = SDMMC_FREQ_HIGHSPEED;
    host.pwr_ctrl_handle = s_pwr_ctrl;

    /* Slot 0 dùng IO MUX cố định: không điền chân. */
    const sdmmc_slot_config_t slot_cfg = {
        .cd = SDMMC_SLOT_NO_CD,
        .wp = SDMMC_SLOT_NO_WP,
        .width = width,
        .flags = 0,
    };

    return esp_vfs_fat_sdmmc_mount(P4_SD_MOUNT_POINT, &host, &slot_cfg, &mount_cfg, &s_card);
}

bool p4_sd_mount(bool format_if_mount_failed) {
    if (s_card != NULL) {
        return true;
    }

    /* 1. Cấp điện cho khe thẻ: bắt buộc trước khi mount. */
    const sd_pwr_ctrl_ldo_config_t ldo_cfg = {
        .ldo_chan_id = P4_SD_LDO_CHAN,
    };
    esp_err_t err = sd_pwr_ctrl_new_on_chip_ldo(&ldo_cfg, &s_pwr_ctrl);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "khong tao duoc LDO chan %d cho the SD (%s)", P4_SD_LDO_CHAN,
                 esp_err_to_name(err));
        s_pwr_ctrl = NULL;
        return false;
    }
    ESP_LOGI(TAG, "LDO chan %d da cap dien cho khe the", P4_SD_LDO_CHAN);

    /* 2. Thử 4-bit (nhanh nhất), rồi lùi 1-bit nếu thẻ/đế không chịu. */
    int used_width = 4;
    err = mount_with_width(4, format_if_mount_failed);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "mount 4-bit that bai (%s), thu lai 1-bit", esp_err_to_name(err));
        used_width = 1;
        err = mount_with_width(1, format_if_mount_failed);
    }

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "khong mount duoc the SD (%s). Kiem tra: the da cam chua, "
                      "dinh dang FAT32, va chan theo BSP D0=%d D1=%d D2=%d D3=%d CMD=%d CLK=%d",
                 esp_err_to_name(err), P4_SD_D0, P4_SD_D1, P4_SD_D2, P4_SD_D3, P4_SD_CMD,
                 P4_SD_CLK);
        return false;
    }

    ESP_LOGI(TAG, "the SD da mount tai %s (%d-bit)", P4_SD_MOUNT_POINT, used_width);
    return true;
}

void p4_sd_unmount(void) {
    if (s_card == NULL) {
        return;
    }
    esp_vfs_fat_sdcard_unmount(P4_SD_MOUNT_POINT, s_card);
    s_card = NULL;
}

bool p4_sd_is_mounted(void) { return s_card != NULL; }

void p4_sd_print_info(void) {
    if (s_card == NULL) {
        ESP_LOGW(TAG, "chua mount the SD");
        return;
    }
    sdmmc_card_print_info(stdout, s_card);
}

long p4_sd_bench_read(const char *path, size_t chunk_bytes, double *out_mbps) {
    if (out_mbps != NULL) {
        *out_mbps = 0.0;
    }
    if (path == NULL || chunk_bytes == 0) {
        return -1;
    }

    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        ESP_LOGE(TAG, "khong mo duoc %s", path);
        return -1;
    }

    /* Buffer đệm cấp phát tĩnh trên heap nội bộ: đủ lớn để đo băng thông thật. */
    uint8_t *buf = (uint8_t *)malloc(chunk_bytes);
    if (buf == NULL) {
        ESP_LOGE(TAG, "khong du RAM cho buffer %u B", (unsigned)chunk_bytes);
        fclose(f);
        return -1;
    }

    long total = 0;
    const int64_t t0 = esp_timer_get_time();
    for (;;) {
        const size_t n = fread(buf, 1, chunk_bytes, f);
        if (n == 0) {
            break;
        }
        total += (long)n;
    }
    const int64_t dt_us = esp_timer_get_time() - t0;

    free(buf);
    fclose(f);

    if (dt_us <= 0) {
        return total;
    }
    if (out_mbps != NULL) {
        /* bytes / microsecond = MB/s. */
        *out_mbps = (double)total / (double)dt_us;
    }
    ESP_LOGI(TAG, "doc %ld B trong %.1f ms -> %.2f MB/s", total, (double)dt_us / 1000.0,
             out_mbps != NULL ? *out_mbps : 0.0);
    return total;
}
