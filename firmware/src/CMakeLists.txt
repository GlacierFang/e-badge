# 固件组件声明（ESP-IDF）
#
# 注意：PlatformIO + ESP-IDF 工程里，**组件必须显式 REQUIRES**，
# 否则 IDF 只构建 main 依赖图里的组件 —— 少写一个就会出现
# "fatal error: xxx.h: No such file or directory"（2026-12-17 踩过）。
#
# 蓝牙宿主用 **NimBLE**（C3 只有 400KB RAM，Bluedroid 太重）。

file(GLOB_RECURSE SRCS "*.c")

idf_component_register(
    SRCS ${SRCS}
    INCLUDE_DIRS "."
    REQUIRES
        bt
        driver
        esp_event
        esp_http_client
        esp_netif
        esp_timer
        esp_wifi
        esp_littlefs
        esp_sntp
        json
        mbedtls
        esp-tls
        nvs_flash
)
