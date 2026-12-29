#include "led_protocol_test.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "driver/gpio.h"
#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

namespace {

constexpr char kTag[] = "LED_TEST";
constexpr gpio_num_t kDataGpio = GPIO_NUM_18;
constexpr std::uint32_t kRmtResolutionHz = 20'000'000;
constexpr std::uint16_t kResetLowTicks = 6'000;
constexpr std::size_t kPixelCount = 2;
constexpr std::size_t kTotalSymbolCount = kPixelCount * 24 + 1;
constexpr std::uint8_t kTestBrightness = 32;

struct Pixel {
    std::uint8_t red;
    std::uint8_t green;
    std::uint8_t blue;
};

struct Frame {
    Pixel first;
    Pixel second;
};

struct TimingProfile {
    const char* name;
    std::uint16_t bit0High;
    std::uint16_t bit0Low;
    std::uint16_t bit1High;
    std::uint16_t bit1Low;
};

struct NamedFrame {
    Frame frame;
    const char* description;
};

constexpr TimingProfile kTiming{"800 kHz candidate A", 8, 17, 16, 9};

// Bytes are deliberately sent in RGB order. Each step lights only one
// transmitted byte in one pixel, allowing the physical channel mapping
// to be identified without the other pixel affecting the observation.
constexpr NamedFrame kFrames[] = {
    {{{kTestBrightness, 0, 0}, {0, 0, 0}}, "LED 1: first byte only"},
    {{{0, kTestBrightness, 0}, {0, 0, 0}}, "LED 1: second byte only"},
    {{{0, 0, kTestBrightness}, {0, 0, 0}}, "LED 1: third byte only"},
    {{{0, 0, 0}, {kTestBrightness, 0, 0}}, "LED 2: first byte only"},
    {{{0, 0, 0}, {0, kTestBrightness, 0}}, "LED 2: second byte only"},
    {{{0, 0, 0}, {0, 0, kTestBrightness}}, "LED 2: third byte only"},
};

enum class Command : std::uint8_t {
    Next,
    Restart,
    Status,
};

rmt_channel_handle_t s_txChannel = nullptr;
rmt_encoder_handle_t s_copyEncoder = nullptr;
QueueHandle_t s_commandQueue = nullptr;

rmt_symbol_word_t makeBitSymbol(bool bit)
{
    rmt_symbol_word_t symbol = {};
    symbol.level0 = 1;
    symbol.duration0 = bit ? kTiming.bit1High : kTiming.bit0High;
    symbol.level1 = 0;
    symbol.duration1 = bit ? kTiming.bit1Low : kTiming.bit0Low;
    return symbol;
}

void initializeRmt()
{
    rmt_tx_channel_config_t channelConfig = {};
    channelConfig.clk_src = RMT_CLK_SRC_DEFAULT;
    channelConfig.gpio_num = kDataGpio;
    channelConfig.mem_block_symbols = 64;
    channelConfig.resolution_hz = kRmtResolutionHz;
    channelConfig.trans_queue_depth = 1;
    channelConfig.flags.invert_out = false;
    channelConfig.flags.with_dma = false;

    ESP_ERROR_CHECK(rmt_new_tx_channel(&channelConfig, &s_txChannel));

    rmt_copy_encoder_config_t encoderConfig = {};
    ESP_ERROR_CHECK(rmt_new_copy_encoder(&encoderConfig, &s_copyEncoder));
    ESP_ERROR_CHECK(rmt_enable(s_txChannel));

    ESP_LOGI(kTag, "RMT ready: GPIO %d, resolution %lu Hz",
             static_cast<int>(kDataGpio),
             static_cast<unsigned long>(kRmtResolutionHz));
}

void transmitFrame(const Frame& frame)
{
    // Raw RGB byte order: first, second, third byte for each pixel.
    const std::array<std::uint8_t, kPixelCount * 3> bytes = {
        frame.first.red, frame.first.green, frame.first.blue,
        frame.second.red, frame.second.green, frame.second.blue
    };

    std::array<rmt_symbol_word_t, kTotalSymbolCount> symbols = {};
    std::size_t symbolOffset = 0;

    for (const std::uint8_t byte : bytes) {
        for (int bitIndex = 7; bitIndex >= 0; --bitIndex) {
            const bool bit = (byte & (1U << bitIndex)) != 0;
            symbols[symbolOffset++] = makeBitSymbol(bit);
        }
    }

    rmt_symbol_word_t resetSymbol = {};
    resetSymbol.level0 = 0;
    resetSymbol.duration0 = kResetLowTicks;
    resetSymbol.level1 = 0;
    resetSymbol.duration1 = 1;
    symbols[symbolOffset] = resetSymbol;

    rmt_transmit_config_t transmitConfig = {};
    transmitConfig.loop_count = 0;
    transmitConfig.flags.eot_level = 0;

    ESP_ERROR_CHECK(rmt_transmit(
        s_txChannel,
        s_copyEncoder,
        symbols.data(),
        sizeof(symbols),
        &transmitConfig));
    ESP_ERROR_CHECK(rmt_tx_wait_all_done(s_txChannel, 1000));
}

Frame makeBlackFrame()
{
    return {{0, 0, 0}, {0, 0, 0}};
}

void printHelp()
{
    ESP_LOGI(kTag, "Commands: next, restart, status, help (then Enter)");
    ESP_LOGI(kTag, "Each test lights only one byte of one pixel.");
}

void serialCommandTask(void*)
{
    char line[32] = {};
    std::size_t length = 0;

    while (true) {
        const int input = std::getchar();
        if (input == EOF) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        const char ch = static_cast<char>(input);
        if (ch == '\r' || ch == '\n') {
            if (length == 0) {
                continue;
            }

            line[length] = '\0';
            length = 0;

            if (std::strcmp(line, "help") == 0) {
                printHelp();
                continue;
            }

            Command command;
            if (std::strcmp(line, "next") == 0) {
                command = Command::Next;
            } else if (std::strcmp(line, "restart") == 0) {
                command = Command::Restart;
            } else if (std::strcmp(line, "status") == 0) {
                command = Command::Status;
            } else {
                ESP_LOGW(kTag, "Unknown command: '%s'. Type 'help'.", line);
                continue;
            }

            if (s_commandQueue != nullptr) {
                xQueueSend(s_commandQueue, &command, 0);
            }
            continue;
        }

        if (ch == '\b' || ch == 0x7f) {
            if (length > 0) {
                --length;
            }
            continue;
        }

        if (ch >= 32 && ch <= 126) {
            if (length < sizeof(line) - 1) {
                line[length++] = ch;
            } else {
                length = 0;
                ESP_LOGW(kTag, "Command too long; input cleared.");
            }
        }
    }
}

void showCurrentPattern(std::size_t patternIndex)
{
    const NamedFrame& pattern = kFrames[patternIndex];

    ESP_LOGI(kTag, "");
    ESP_LOGI(kTag, "========== CHANNEL TEST %u/%u ==========",
             static_cast<unsigned>(patternIndex + 1),
             static_cast<unsigned>(sizeof(kFrames) / sizeof(kFrames[0])));
    ESP_LOGI(kTag, "TIMING: %s", kTiming.name);
    ESP_LOGI(kTag, "PATTERN: %s", pattern.description);
    ESP_LOGI(kTag, "Observe both LEDs, then type 'next' + Enter.");
    transmitFrame(pattern.frame);
}

} // namespace

void led_protocol_test_run()
{
    initializeRmt();

    s_commandQueue = xQueueCreate(4, sizeof(Command));
    ESP_ERROR_CHECK(s_commandQueue == nullptr ? ESP_ERR_NO_MEM : ESP_OK);

    const BaseType_t taskCreated = xTaskCreate(
        serialCommandTask, "led_serial_cmd", 3072, nullptr, 5, nullptr);
    ESP_ERROR_CHECK(taskCreated == pdPASS ? ESP_OK : ESP_FAIL);

    ESP_LOGW(kTag, "Manual two-pixel channel mapping test. DATA=GPIO%d, brightness=%u.",
             static_cast<int>(kDataGpio), static_cast<unsigned>(kTestBrightness));
    printHelp();

    constexpr std::size_t patternCount = sizeof(kFrames) / sizeof(kFrames[0]);
    std::size_t patternIndex = 0;
    showCurrentPattern(patternIndex);

    while (true) {
        Command command;
        if (xQueueReceive(s_commandQueue, &command, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        if (command == Command::Status) {
            showCurrentPattern(patternIndex);
            continue;
        }

        if (command == Command::Restart) {
            patternIndex = 0;
            showCurrentPattern(patternIndex);
            continue;
        }

        transmitFrame(makeBlackFrame());
        patternIndex = (patternIndex + 1) % patternCount;
        showCurrentPattern(patternIndex);
    }
}
