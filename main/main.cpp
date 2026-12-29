#include <cstdint>

#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {
constexpr char kTag[] = "LED_DRIVER";
constexpr TickType_t kHeartbeatPeriod = pdMS_TO_TICKS(2000);
}

extern "C" void app_main(void)
{
    ESP_LOGI(kTag, "========================================");
    ESP_LOGI(kTag, " LED_Driver - ESP32 connection test");
    ESP_LOGI(kTag, " ESP-IDF version: %s", esp_get_idf_version());
    ESP_LOGI(kTag, " Firmware started successfully.");
    ESP_LOGI(kTag, "========================================");

    std::uint32_t heartbeat = 0;

    while (true) {
        ++heartbeat;

        ESP_LOGI(
            kTag,
            "Heartbeat #%lu | free heap: %lu bytes",
            static_cast<unsigned long>(heartbeat),
            static_cast<unsigned long>(esp_get_free_heap_size())
        );

        vTaskDelay(kHeartbeatPeriod);
    }
}
