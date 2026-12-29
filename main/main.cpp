#include "led_protocol_test.hpp"

#include "esp_log.h"
#include "esp_system.h"

namespace {
constexpr char kTag[] = "LED_DRIVER";
}

extern "C" void app_main(void)
{
    ESP_LOGI(kTag, "========================================");
    ESP_LOGI(kTag, " LED_Driver - LED protocol experiment");
    ESP_LOGI(kTag, " ESP-IDF version: %s", esp_get_idf_version());
    ESP_LOGI(kTag, " Firmware started successfully.");
    ESP_LOGI(kTag, "========================================");

    led_protocol_test_run();
}
