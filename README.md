# LumaOS-CYD

Plasma-inspired firmware for ESP32-2432S028 2USB with ST7789 and resistive touch.

[Web flash 0.5.0](https://arthurklunder-sudo.github.io/LumaOS-CYD/?v=0.5.0) · [Releases](https://github.com/Arthurklunder-sudo/LumaOS-CYD/releases)

## Apps

- Music player with MP3 and PCM WAV, independent decoder task and adjustable gain limit
- EPUB reader for /epub with text size and last reading position
- Read-only file browser
- Stopwatch with laps
- Color studio with six accent colors
- Snake with touch direction controls
- Memory sequence game

Use the top-right button on the desktop to switch between the two app pages.

## SD folders

In Instellingen > Meer opties > Schermkleuren, tap SD-mappen maken. This creates /Music, /epub, /Documents, /Pictures and /Games if absent. Existing files are left unchanged. Use a FAT32 microSD card.

## Audio

The decoder runs on a separate ESP32 task with a larger DAC buffer. The default music gain limit is 8%. Adjust Muziekgrens in settings to 15% or 25% if needed. The music app volume operates within that limit. Idle GPIO26 is held low.

## Build

Arduino IDE with ESP32 core 3.x, Adafruit ST7735 and ST7789 Library, Adafruit GFX Library and ESP8266Audio. Select ESP32 Dev Module and open CydHome/CydHome.ino. Calibrate touch on first boot. ESP8266Audio is GPL-3.0.

## Installation

Use desktop Chrome or Edge and a USB data cable. Flashing replaces existing firmware. Back up needed data first. This build targets ST7789 2USB boards. ILI9341 boards can use the older v0.1.0 release.

Physical playback and touch behavior remain untested.
