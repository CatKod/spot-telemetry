/**
 * @file app_gateway.h
 * @brief Vong lap trung tam ESP32-S3: nhan frame tu 3 node, quyet dinh, phat MQTT.
 */
#ifndef APP_GATEWAY_H
#define APP_GATEWAY_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Task chinh. Chay mai mai. */
void app_gateway_run(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_GATEWAY_H */
