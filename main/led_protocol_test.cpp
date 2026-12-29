#include "led_protocol_test.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

#include "driver/gpio.h"
#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

constexpr char kTag[] = "LED_TEST";

// Change this only if the DATA wire is connected to another ESP32 GPIO.
constexpr gpio_num_t kDataGpio = GPIO_NUM_18;

// 20 MHz RMT resolution gives 50 ns per tick.
constexpr std::uint32_t kRmtResolutionHz = 20'000'000;
constexpr std::uint16_t kResetLowTicks = 6'000; // 300 us
constexpr std::size_t kPixelCount = 2;
constexpr std::size_t kBitsPerPixel = 24;
constexpr std::size_t kDataSymbolCount = kPixelCount * kBitsPerPixel;
constexpr std::size_t kTotalSymbolCount = kDataSymbolCount + 1;
constexpr std::uint8_t kTestBrightness = 32; // About 12.5% of full scale
constexpr TickType_t kPatternHoldMs = 3000;
constexpr TickType_t kBlackHoldMs = 2000;

struct Pixel {
    std::uint8_t red;
    std::uint8_t green;
    std::uint8_t blue;
};

struct Frame {
    Pixel first;
    Pixel second;
};

enum class ColorOrder {
    Grb,
    Rgb,
};

struct TimingProfile {
    const char* name;
    std::uint16_t bit0High;
    std::uint16_t bit0Low;
    std::uint16_t bit1High;
    std::uint16_t bit1Low;
};

struct TestCase {
    TimingProfile timing;
    ColorOrder order;
    const char* label;
};

// Tick durations at 20 MHz (one tick = 50 ns).
// These are diagnostic timing candidates, not a claim that the lamp model
// uses any particular LED controller IC.
constexpr TestCase kTestCases[] = {
    {{"800 kHz candidate A", 8, 17, 16, 9}, ColorOrder::Grb, "800 kHz A / GRB"},
    {{"800 kHz candidate A", 8, 17, 16, 9}, ColorOrder::Rgb, "800 kHz A / RGB"},
    {{"800 kHz candidate B", 6, 18, 12, 12}, ColorOrder::Grb, "800 kHz B / GRB"},
    {{"800 kHz candidate B", 6, 18, 12, 12}, ColorOrder::Rgb, "800 kHz B / RGB"},
    {{"400 kHz legacy candidate", 10, 40, 24, 26}, ColorOrder::Grb, "400 kHz / GRB"},
    {{"400 kHz legacy candidate", 10, 40, 24, 26}, ColorOrder::Rgb, "400 kHz / RGB"},
};

struct NamedFrame {
    Frame frame;
    const char* description;
};

constexpr NamedFrame kFrames[] = {
    {{{kTestBrightness, 0, 0}, {0, kTestBrightness, 0}}, "pixel 1 RED, pixel 2 GREEN"},
    {{{0, kTestBrightness, 0}, {0, 0, kTestBrightness}}, "pixel 1 GREEN, pixel 2 BLUE"},
    {{{0, 0, kTestBrightness}, {kTestBrightness, 0, 0}}, "pixel 1 BLUE, pixel 2 RED"},
    {{{kTestBrightness, 12, 0}, {0, 20, kTestBrightness}}, "pixel 1 AMBER, pixel 2 CYAN"},
};

rmt_channel_handle_t s_txChannel = nullptr;
rmt_encoder_handle_t s_copyEncoder = nullptr;

void appendPixelBytes(
    std::array<std::uint8_t, kPixelCount * 3>& bytes,
    std::size_t& offset,
    const Pixel& pixel,
    ColorOrder order)
{
    if (order == ColorOrder::Grb) {
        bytes[offset++] = pixel.green;
        bytes[offset++] = pixel.red;
        bytes[offset++] = pixel.blue;
    } else {
        bytes[offset++] = pixel.red;
        bytes[offset++] = pixel.green;
        bytes[offset++] = pixel.blue;
    }
}

rmt_symbol_word_t makeBitSymbol(
    bool bit,
    const TimingProfile& timing)
{
    rmt_symbol_word_t symbol = {};
    symbol.level0 = 1;
    symbol.duration0 = bit ? timing.bit1High : timing.bit0High;
    symbol.level1 = 0;
    symbol.duration1 = bit ? timing.bit1Low : timing.bit0Low;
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

    ESP_LOGI(
        kTag,
        "RMT ready: GPIO %d, resolution %lu Hz",
        static_cast<int>(kDataGpio),
        static_cast<unsigned long>(kRmtResolutionHz));
}

void transmitFrame(const Frame& frame, const TestCase& testCase)
{
    std::array<std::uint8_t, kPixelCount * 3> bytes = {};
    std::size_t byteOffset = 0;

    appendPixelBytes(bytes, byteOffset, frame.first, testCase.order);
    appendPixelBytes(bytes, byteOffset, frame.second, testCase.order);

    std::array<rmt_symbol_word_t, kTotalSymbolCount> symbols = {};
    std::size_t symbolOffset = 0;

    // WS281x-style protocols send the most significant bit first.
    for (const std::uint8_t byte : bytes) {
        for (int bitIndex = 7; bitIndex >= 0; --bitIndex) {
            const bool bit = (byte & (1U << bitIndex)) != 0;
            symbols[symbolOffset++] = makeBitSymbol(bit, testCase.timing);
        }
    }

    // Keep DATA low long enough to latch the frame on common addressable LEDs.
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

} // namespace

void led_protocol_test_run()
{
    initializeRmt();

    ESP_LOGW(kTag, "Diagnostic mode: two pixels only, low brightness.");
    ESP_LOGW(kTag, "GPIO %d is DATA. Keep the original controller disconnected.",
             static_cast<int>(kDataGpio));
    ESP_LOGW(kTag, "Watch the serial log: each timing/order candidate is labelled.");

    constexpr std::size_t testCaseCount = sizeof(kTestCases) / sizeof(kTestCases[0]);
    constexpr std::size_t frameCount = sizeof(kFrames) / sizeof(kFrames[0]);

    std::size_t cycle = 0;

    while (true) {
        ++cycle;
        ESP_LOGI(kTag, "========== TEST CYCLE %lu ==========",
                 static_cast<unsigned long>(cycle));

        for (std::size_t testIndex = 0; testIndex < testCaseCount; ++testIndex) {
            const TestCase& testCase = kTestCases[testIndex];

            ESP_LOGI(
                kTag,
                "TEST %u/%u: %s | timing: %s | T0=%u/%u ticks, T1=%u/%u ticks",
                static_cast<unsigned>(testIndex + 1),
                static_cast<unsigned>(testCaseCount),
                testCase.label,
                testCase.timing.name,
                testCase.timing.bit0High,
                testCase.timing.bit0Low,
                testCase.timing.bit1High,
                testCase.timing.bit1Low);

            for (std::size_t frameIndex = 0; frameIndex < frameCount; ++frameIndex) {
                ESP_LOGI(
                    kTag,
                    "PATTERN %u/%u: %s (hold %lu ms)",
                    static_cast<unsigned>(frameIndex + 1),
                    static_cast<unsigned>(frameCount),
                    kFrames[frameIndex].description,
                    static_cast<unsigned long>(kPatternHoldMs));

                transmitFrame(kFrames[frameIndex].frame, testCase);
                vTaskDelay(pdMS_TO_TICKS(kPatternHoldMs));
            }

            ESP_LOGI(kTag, "PATTERN: both pixels BLACK (hold %lu ms)",
                     static_cast<unsigned long>(kBlackHoldMs));
            transmitFrame(makeBlackFrame(), testCase);
            vTaskDelay(pdMS_TO_TICKS(kBlackHoldMs));
        }

        ESP_LOGI(kTag, "End of cycle. Repeating test candidates.");
        vTaskDelay(pdMS_TO_TICKS(1500));
    }
}
