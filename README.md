# LED_Driver

Firmware test project for an ESP32-WROOM-32 DevKit, built with native ESP-IDF and C++ (no Arduino framework).

## What this first test does

- Boots the ESP32 and prints a startup banner to UART0.
- Prints the ESP-IDF version.
- Prints a heartbeat and free heap amount every 2 seconds.

This confirms that the project compiles, the firmware can be flashed, and the serial monitor can communicate with the board. It does not drive the LED string yet.

## Requirements

- ESP-IDF 6.1.1 installed and activated in an ESP-IDF PowerShell terminal.
- Target board: classic ESP32 (ESP32-WROOM-32).
- USB data cable connected to the DevKit.

## Build

Run these commands from the project root in an activated ESP-IDF PowerShell terminal:

```powershell
idf.py set-target esp32
idf.py build
```

## Flash and monitor

Find the board's COM port in Device Manager under **Ports (COM & LPT)**, then replace `COM5` below with the actual port:

```powershell
idf.py -p COM5 flash monitor
```

A successful run prints `LED_Driver - ESP32 connection test`, followed by a heartbeat every two seconds.

Exit the serial monitor with `Ctrl+]`.

## Hardware safety

This test only uses the ESP32's UART over USB. Do not connect the LED string to the ESP32 yet. We will first verify the LED wiring, power budget, data direction, and signal-level requirements before connecting GPIO to the LEDs.
