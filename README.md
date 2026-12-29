# LED_Driver

Native ESP-IDF firmware for an ESP32-WROOM-32 DevKit. The project uses C++ and the ESP-IDF RMT driver; it does not use the Arduino framework.

## Current firmware: two-pixel protocol timing experiment

The firmware repeatedly tests two addressable RGB pixels using the ESP32 RMT transmitter on **GPIO18**.

It cycles through six labelled candidates:

1. 800 kHz timing candidate A, GRB byte order
2. 800 kHz timing candidate A, RGB byte order
3. 800 kHz timing candidate B, GRB byte order
4. 800 kHz timing candidate B, RGB byte order
5. 400 kHz legacy timing candidate, GRB byte order
6. 400 kHz legacy timing candidate, RGB byte order

Each candidate sends four low-brightness colour patterns to two pixels, sends a black frame, and then moves to the next candidate. The serial monitor prints the active candidate so the visual result can be matched to the log.

**Important:** these are diagnostic timing candidates, not an identification of the LED controller IC or proof that the product uses WS2812, SK6812, or WS2811. The test only transmits data; it cannot detect whether a pixel accepted the frame. A visual response is required.

## Hardware wiring for the two cut-off pixels

Only connect the two-pixel test segment after identifying its DATA input side and confirming the three wires:

| ESP32 DevKit | LED segment |
|---|---|
| GPIO18 | DATA (labelled V+ on the original controller) through a 330–470 ohm series resistor |
| GND | V- |
| VIN / 5V | VCC |

- Power the ESP32 through USB. The DevKit's VIN/5V pin should measure approximately 5 V when USB-powered.
- Keep the original LED controller disconnected while testing.
- Do not connect 5 V to any ESP32 GPIO.
- The ESP32 output is 3.3 V logic. Some 5 V LED controllers require a 5 V logic-high signal; if there is no response after verifying wiring and direction, a 74AHCT125/74HCT14 level shifter may be needed. Do not treat a failed 3.3 V signal-level test as proof that the timing protocol is wrong.
- This test uses only two pixels and low colour values to keep current demand low. Stop if the DevKit, wiring, or LED segment becomes hot or behaves unexpectedly.

## Requirements

- ESP-IDF 6.1.1 installed and activated in an ESP-IDF PowerShell terminal.
- Target: classic ESP32 (ESP32-WROOM-32).
- USB data cable.
- Two-pixel LED segment with DATA input direction identified.

## Build

Run from the project root in an activated ESP-IDF PowerShell terminal:

```powershell
idf.py set-target esp32
idf.py build
```

## Flash and monitor

Replace COM5 if Windows assigns a different port:

```powershell
idf.py -p COM5 flash monitor
```

Watch for log lines such as:

```text
LED_TEST: TEST 1/6: 800 kHz A / GRB
LED_TEST: TEST 2/6: 800 kHz A / RGB
...
```

Record the exact test label when the two pixels visibly respond and describe the colours shown. Exit the monitor with `Ctrl+]`.

## Current limitations

- The firmware tests a small selection of common one-wire pulse timings and two common byte orders. It does not cover every proprietary LED protocol.
- It does not reverse-engineer the original Bluetooth controller.
- It does not automatically detect a successful frame.
- The GPIO number and candidate timing values are currently compile-time constants in `main/led_protocol_test.cpp`.
