# Component rieng cho panel JD9365 10.1" (800x1280) tren JC-ESP32P4-M3-DEV.
#
# Vi sao vendor tai cho thay vi dung component registry: panel nay khong co trong
# ESP-IDF v5.5.3. Driver duy nhat da chay that tren dung board nay la ban hang
# giao kem trong 1-Demo/ARDUINO-DEMO/jc_esp32p4_m3_lvgl_v8/src/lcd/. Chep nguyen
# van, chi doi vi tri file, de giu dung bang lenh init cua nha san xuat.

idf_component_register(
    SRCS "esp_lcd_jd9365_10_1.c"
    INCLUDE_DIRS "include"
    REQUIRES
        esp_lcd
        esp_driver_gpio
        esp_driver_i2c
)
