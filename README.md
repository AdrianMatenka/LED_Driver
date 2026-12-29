# LED_Driver

Native ESP-IDF firmware for an ESP32-WROOM-32 DevKit. The project uses C++ and the ESP-IDF RMT driver; it does not use the Arduino framework.

## Current firmware: manual two-pixel protocol experiment

The firmware tests two addressable RGB pixels using the ESP32 RMT transmitter on **GPIO18**. It starts with one pattern and waits for a command from the serial monitor. It does not automatically advance.

### Serial commands

Type a command in the `idf.py monitor` window and press Enter:

- `next` — show the next colour pattern. After pattern 4, it clears the pixels and advances to the next timing / byte-order candidate.
- `restart` — return to pattern 1 of the current candidate.
- `status` — resend and display the current pattern.
- `help` — print the command list.

### Test candidates

1. 800 kHz timing candidate A, GRB byte order
2. 800 kHz timing candidate A, RGB byte order
3. 800 kHz timing candidate B, GRB byte order
4. 800 kHz timing candidate B, RGB byte order
5. 400 kHz legacy timing candidate, GRB byte order
6. 400 kHz legacy timing candidate, RGB byte order

Patterns identify the expected colours for pixel 1 and pixel 2 in the serial log. Brightness is limited to 32/255.

These are diagnostic timing candidates, not an identification of the LED controller IC or proof that the product uses WS2812, SK6812, or WS2811. The test only transmits data; it cannot detect whether a pixel accepted the frame. A visual response is required.

## Hardware wiring for the two cut-off pixels

| ESP32 DevKit | LED segment |
|---|---|
| GPIO18 | DATA (labelled V+ on the original controller) through a 330–470 ohm series resistor |
| GND | V- |
| VIN / 5V | VCC |

- Keep the original LED controller disconnected.
- Do not connect 5 V to any ESP32 GPIO.
- The ESP32 output is 3.3 V logic. Some 5 V LED controllers require a 5 V logic-high signal; if there is no response after verifying wiring and direction, a 74AHCT125/74HCT14 level shifter may be needed.
- This test uses only two pixels and low colour values. Stop if the DevKit, wiring, or LED segment becomes hot or behaves unexpectedly.

## Requirements

- ESP-IDF 6.1.1 installed and activated in an ESP-IDF PowerShell terminal.
- Target: classic ESP32.
- USB data cable.
- Two-pixel LED segment with DATA input direction identified.

## Build

```powershell
idf.py set-target esp32
idf.py build
```

## Flash and monitor

Replace COM5 if Windows assigns a different port:

```powershell
idf.py -p COM5 flash monitor
```

When the monitor starts, the first pattern is displayed and the firmware waits. Type `next` and press Enter to step through the test.

Exit the monitor with `Ctrl+]`.

## Current limitations

- The firmware tests a small selection of common one-wire pulse timings and two common byte orders. It does not cover every proprietary LED protocol.
- It does not reverse-engineer the original Bluetooth controller.
- It does not automatically detect a successful frame.
- The GPIO number and candidate timing values are compile-time constants in `main/led_protocol_test.cpp`.
