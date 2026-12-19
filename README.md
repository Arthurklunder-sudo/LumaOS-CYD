# LumaOS-CYD

Android-inspired touchscreen firmware for the original ESP32-2432S028R (ILI9341 and resistive touch).

## Install

[Web flash](https://arthurklunder-sudo.github.io/LumaOS-CYD/) · [Releases](https://github.com/Arthurklunder-sudo/LumaOS-CYD/releases)

Use desktop Chrome or Edge and a USB data cable. Flashing replaces existing firmware. Back up data first. Other CYD revisions, including 2USB boards, may require different pin settings.

## Features

- Home screen, settings, dark/light theme and brightness
- Speaker tones on GPIO26, touch calibration and screen timeout
- Read-only SD browser and ASCII text preview
- Settings saved across restarts

## Build locally

Install Arduino IDE, ESP32 board package 3.x, Adafruit ILI9341 and Adafruit GFX Library with dependencies. Open `CydHome/CydHome.ino` and select ESP32 Dev Module. On first boot tap the three calibration crosses.

Use a FAT32 microSD card. Connect a suitable passive speaker only to the board's amplified speaker connector, after checking your revision's specifications. Never connect a speaker directly to a GPIO.

## Status

Experimental. Hardware operation has not been verified. The browser installer requires a successful build and GitHub Pages deployment. See `RELEASE_NOTES.md` for the first release.

Hardware reference: [CYD pinout](https://github.com/khanhj/ESP32_2432S028/blob/main/PINS.md).
