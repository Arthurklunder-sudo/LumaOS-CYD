# LumaOS-CYD v0.3.0 — Music
Experimental release for the ESP32-2432S028 2USB with ST7789 and resistive touch.

- Text is clipped to its cards and buttons.
- The speaker GPIO is held low when audio is idle.
- Music app with MP3 and PCM WAV playback from microSD.
- Tap a music file in the file browser to play it.
- Play/pause, previous/next and volume controls.
- Updated rounded cards and record artwork.

[Web flash](https://arthurklunder-sudo.github.io/LumaOS-CYD/?v=0.3.0)

Flashing replaces existing firmware. Hardware playback and noise reduction have not been tested on a physical board. Some 2USB boards use ILI9341; use the earlier release for those.

Audio decoding uses ESP8266Audio (GPL-3.0).
