# LumaOS-CYD

Android-inspired touchscreen firmware for ESP32 CYD boards.

[Web flash for 2USB ST7789](https://arthurklunder-sudo.github.io/LumaOS-CYD/) · [Releases](https://github.com/Arthurklunder-sudo/LumaOS-CYD/releases)

## Hardware

The main branch targets the ESP32-2432S028 2USB with ST7789 and XPT2046 resistive touch. Some 2USB batches use ILI9341. For ILI9341 use [v0.1.0](https://github.com/Arthurklunder-sudo/LumaOS-CYD/releases/tag/v0.1.0). ESP32-S3 and capacitive models are not supported.

## Features

- Home screen and settings for brightness, theme, sound and screen timeout
- Soft DAC navigation tones on GPIO26
- Touch calibration and saved settings
- Read-only microSD browser and ASCII text preview

## Build

Use Arduino IDE with ESP32 core 3.x, Adafruit ST7735 and ST7789 Library, and Adafruit GFX Library with dependencies. Open `CydHome/CydHome.ino` and select ESP32 Dev Module. Tap the three crosses on first boot. Use a FAT32 microSD card.

Connect a suitable passive speaker to the board's amplified speaker connector after checking the specifications for your revision. Never connect a speaker directly to a GPIO.

## Web installation

Use desktop Chrome or Edge and a USB data cable. Flashing replaces the current firmware. Back up needed data first. The firmware has not been tested on physical hardware.

Hardware reference: [2USB ST7789 notes](https://github.com/ShanukJ/cyd-starlink/blob/main/docs/hardware/esp32-2432s028-st7789.md).
