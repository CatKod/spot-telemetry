/**
 * @file cam_health.c
 * @brief Dinh dang suc khoe node CAM thanh JSON. Logic thuan, test tren host.
 */

#include "cam_health.h"

#include <stdio.h>
#include <string.h>

/* Mot dong JSON du dai cho moi truong tren. */
#define HEALTH_JSON_MAX 512

const char *cam_reset_reason_name(cam_reset_reason_t reason) {
    switch (reason) {
        case CAM_RST_POWERON:
            return "poweron";
        case CAM_RST_EXT:
            return "external_pin";
        case CAM_RST_SW:
            return "software";
        case CAM_RST_PANIC:
            return "panic";
        case CAM_RST_INT_WDT:
            return "interrupt_watchdog";
        case CAM_RST_TASK_WDT:
            return "task_watchdog";
        case CAM_RST_WDT:
            return "other_watchdog";
        case CAM_RST_DEEPSLEEP:
            return "deep_sleep";
        case CAM_RST_BROWNOUT:
            return "brownout";
        case CAM_RST_SDIO:
            return "sdio";
        case CAM_RST_UNKNOWN:
        default:
            return "unknown";
    }
}

const char *cam_health_verdict(const cam_health_t *h) {
    if (h == NULL) {
        return "unknown";
    }
    /* Brownout truoc tien: no lam moi so do khac khong dang tin. */
    if (h->brownout_count > 0) {
        return "brownout";
    }
    if (h->reset_reason == CAM_RST_PANIC) {
        return "panic";
    }
    if (h->reset_reason == CAM_RST_INT_WDT || h->reset_reason == CAM_RST_TASK_WDT ||
        h->reset_reason == CAM_RST_WDT) {
        return "watchdog";
    }
    if (h->min_free_heap > 0 && h->min_free_heap < 8192) {
        /* Duoi 8 KB thi lan chup tiep theo rat de that bai. */
        return "low_memory";
    }
    return "ok";
}

uint32_t cam_health_qvga_frames_capacity(uint32_t heap_bytes) {
    /*
     * JPEG QVGA da luong tu hoa 12 chiem 10-20 KB. Lay 20 KB lam truong hop
     * xau nhat de khong bao gio hua; tru them 16 KB cho stack va cap phat
     * tam thoi cua driver camera.
     */
    const uint32_t per_frame = 20u * 1024u;
    const uint32_t reserve = 16u * 1024u;
    if (heap_bytes <= reserve) {
        return 0;
    }
    return (heap_bytes - reserve) / per_frame;
}

uint32_t cam_health_frame_capacity(const cam_health_t *h) {
    if (h == NULL) {
        return 0;
    }
    /*
     * Framebuffer chi nam o PSRAM khi build bat PSRAM va board co. Khi
     * trang thai la UNKNOWN (build chua bat) thi driver chac chan dang dung
     * DRAM, nen suc chua phai tinh tu heap noi bo.
     */
    if (h->psram_state == CAM_PSRAM_PRESENT && h->psram_free_bytes > 0) {
        return cam_health_qvga_frames_capacity(h->psram_free_bytes);
    }
    return cam_health_qvga_frames_capacity(h->free_heap);
}

size_t cam_health_build_json(const cam_health_t *h, char *out, size_t out_len) {
    if (h == NULL || out == NULL || out_len == 0) {
        return 0;
    }

    char temp[24];
    if (h->chip_temp_valid) {
        (void)snprintf(temp, sizeof(temp), "%.1f", (double)h->chip_temp_c);
    } else {
        (void)snprintf(temp, sizeof(temp), "null");
    }

    const char *psram =
        h->psram_state == CAM_PSRAM_PRESENT ? "present"
        : h->psram_state == CAM_PSRAM_ABSENT ? "absent"
                                             : "unknown_disabled";

    char buf[HEALTH_JSON_MAX];
    int n = snprintf(
        buf, sizeof(buf),
        "{\"type\":\"health\",\"verdict\":\"%s\",\"reset\":\"%s\",\"brownout_count\":%u,"
        "\"psram\":\"%s\",\"psram_bytes\":%u,\"psram_free\":%u,\"free_heap\":%u,"
        "\"min_free_heap\":%u,\"qvga_capacity\":%u,\"uptime_sec\":%u,"
        "\"frames_captured\":%u,\"frames_failed\":%u,\"chip_temp_c\":%s}",
        cam_health_verdict(h), cam_reset_reason_name(h->reset_reason),
        (unsigned)h->brownout_count, psram, (unsigned)h->psram_bytes,
        (unsigned)h->psram_free_bytes, (unsigned)h->free_heap, (unsigned)h->min_free_heap,
        (unsigned)cam_health_frame_capacity(h), (unsigned)h->uptime_sec,
        (unsigned)h->frames_captured, (unsigned)h->frames_failed, temp);

    if (n < 0 || (size_t)n >= sizeof(buf)) {
        /* snprintf bao trun; khong tra ve nua dong JSON hong. */
        out[0] = '\0';
        return 0;
    }
    if ((size_t)n >= out_len) {
        out[0] = '\0';
        return 0;
    }

    memcpy(out, buf, (size_t)n + 1);
    return (size_t)n;
}
