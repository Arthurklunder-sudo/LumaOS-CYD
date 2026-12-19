# LumaOS-CYD

Plasma-inspired touchscreen firmware for the ESP32-2432S028 2USB with ST7789 and resistive touch.

[Web flash 0.4.0](https://arthurklunder-sudo.github.io/LumaOS-CYD/?v=0.4.0) · [Releases](https://github.com/Arthurklunder-sudo/LumaOS-CYD/releases)

## Features

- Blue desktop panels and rounded controls
- Screen inversion setting under Instellingen > Meer opties > Schermkleuren
- Music player with reduced output level and softer two-note menu sounds
- Read-only SD browser, MP3 and PCM WAV playback
- EPUB reader with text size, page navigation and last reading position
- Touch calibration, brightness and theme settings

## Books

Put EPUB files in the `/epub` folder on a FAT32 microSD card. Open E-reader on the desktop and select a book. EPUB files can also be opened from the file browser. The reader extracts reflowable text in spine order. Images, complex layouts, DRM and ZIP64 are not supported. Latin-1 characters are approximated on the built-in font.

Opening a book stops music playback to free memory. The last book and position are saved in device preferences.

## Build

Use Arduino IDE, ESP32 core 3.x, Adafruit ST7735 and ST7789 Library, Adafruit GFX Library and ESP8266Audio with dependencies. Open `CydHome/CydHome.ino` and select ESP32 Dev Module. Tap the three calibration crosses on first boot.

ESP8266Audio is distributed under GPL-3.0. Review its license before redistributing builds.

## Web installation

Use desktop Chrome or Edge and a USB data cable. Flashing replaces existing firmware. Back up needed data first.

## Hardware

This build targets the ST7789 2USB revision. Some 2USB boards use ILI9341. For those see [v0.1.0](https://github.com/Arthurklunder-sudo/LumaOS-CYD/releases/tag/v0.1.0). ESP32-S3 and capacitive variants are unsupported.

Physical testing is still needed. The audio GPIO is held low when idle, although the amplifier may still produce some noise.

[2USB hardware notes](https://github.com/ShanukJ/cyd-starlink/blob/main/docs/hardware/esp32-2432s028-st7789.md)
