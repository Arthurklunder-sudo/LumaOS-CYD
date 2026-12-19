# LumaOS-CYD

Plasma-inspired touchscreen firmware for ESP32-2432S028 2USB, ST7789.

[Web flash 0.6.0](https://arthurklunder-sudo.github.io/LumaOS-CYD/?v=0.6.0) · [Releases](https://github.com/Arthurklunder-sudo/LumaOS-CYD/releases)

## Desktop and apps

The desktop has three pages. Tap the page button at the top right to cycle through them. Apps include settings, file browser, music, EPUB reader, stopwatch, color studio, Snake, memory, calculator, countdown timer, dice and reaction game.

All screens are composed in RGB565 sprites before being sent to the display. The renderer uses a full-screen sprite when enough memory is available and otherwise uses reusable strips. Back returns to the previous screen or parent folder. Home returns to the desktop.

## SD and audio

Settings can create /Music, /epub, /Documents, /Pictures and /Games. Existing files are preserved. The music decoder runs on a separate task with adjustable gain limit.

## Build and install

Use Arduino IDE with ESP32 core 3.3.3, Adafruit ST7735 and ST7789 Library, Adafruit GFX Library and ESP8266Audio. Select ESP32 Dev Module. Open CydHome/CydHome.ino. ESP8266Audio is GPL-3.0.

Use desktop Chrome or Edge and a USB data cable for web flash. Installation replaces the current firmware. Back up needed data first. Calibrate touch on first boot. This build targets the ST7789 2USB revision. Physical touch, audio and display testing is still needed.
