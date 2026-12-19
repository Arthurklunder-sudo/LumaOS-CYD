# LumaOS-CYD

Android-inspired firmware for the ESP32-2432S028 2USB, ST7789 display and resistive XPT2046 touch.

[Web flash 2USB](https://arthurklunder-sudo.github.io/LumaOS-CYD/?v=0.3.0) · [Releases](https://github.com/Arthurklunder-sudo/LumaOS-CYD/releases)

## Features

- Rounded cards and clipped labels
- Settings for brightness, theme, sound and screen timeout
- Touch calibration and persistent settings
- Read-only SD browser with text preview
- Music player for MP3 and PCM WAV, with playback and volume controls
- Idle speaker output held low to reduce noise

## Music

Place MP3 or standard mono/stereo PCM WAV files on a FAT32 microSD card. Tap a music file in Bestanden to play it. The player uses the current folder as its playlist, up to 128 tracks. The Muziek app initially looks in /Music, then / if that folder is absent. Audio is mixed to mono through the board's amplified speaker connector.

## Build

Use Arduino IDE with ESP32 core 3.x, Adafruit ST7735 and ST7789 Library, Adafruit GFX Library and ESP8266Audio with their dependencies. Open CydHome/CydHome.ino and select ESP32 Dev Module. Tap the three crosses on first boot.

ESP8266Audio is distributed under GPL-3.0. Review its license when redistributing builds.

## Web installation

Use desktop Chrome or Edge with a USB data cable. Flashing replaces the current firmware. Back up needed data first. Use a suitable passive speaker on the board's amplified connector only.

## Hardware

This build targets the common ST7789 2USB revision. Some 2USB boards use ILI9341. For those, see [v0.1.0](https://github.com/Arthurklunder-sudo/LumaOS-CYD/releases/tag/v0.1.0). ESP32-S3 and capacitive variants are not supported. Physical hardware testing is still needed. Holding GPIO26 low reduces software-generated idle noise; amplifier noise may remain.

[2USB hardware notes](https://github.com/ShanukJ/cyd-starlink/blob/main/docs/hardware/esp32-2432s028-st7789.md)
