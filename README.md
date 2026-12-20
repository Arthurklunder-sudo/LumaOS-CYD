# LumaOS-CYD

Plasma-inspired firmware for ESP32-2432S028 2USB, ST7789.

[Web flash 0.8.0](https://arthurklunder-sudo.github.io/LumaOS-CYD/?v=0.8.0) · [Releases](https://github.com/Arthurklunder-sudo/LumaOS-CYD/releases)

## Apps

The desktop has four pages. Use the top-right button to cycle through them. Apps include settings, files, music, EPUB reader, stopwatch, color studio, Snake, memory, calculator, timer, dice, reaction game, photos and video.

## Photos and video

Put JPG/JPEG or uncompressed 24-bit BMP files in /Pictures, and MP4 files in /Videos. Both libraries also include matching files in the SD root. Open files in other folders using Bestanden. JPEG photos must be baseline JPEG. The viewer scales images to fit.

The experimental video player supports non-fragmented avc1 MP4 with H.264 Baseline/CAVLC, up to 176x144 and one reference frame. For sound, place a mono 22050 Hz 16-bit PCM WAV file next to the MP4 with the same base name. The CYD plays the WAV alongside the video. CYD Video Studio creates both files automatically and also includes AAC audio in the MP4. Larger files and other profiles need conversion. For example, with FFmpeg:

```sh
ffmpeg -i input.mp4 -vf "scale=176:144:force_original_aspect_ratio=decrease,pad=176:144:(ow-iw)/2:(oh-ih)/2,setsar=1" -r 10 -c:v libx264 -profile:v baseline -pix_fmt yuv420p -x264-params "ref=1:bframes=0:cabac=0" -an -movflags +faststart cyd.mp4
```

Keep the MP4 and WAV together in /Videos. Pause and resume control both. Close music playback before opening media. The viewer stops music to free memory. TinyH264 is GPL-3.0 and is used for H.264 decoding. See https://github.com/pschatzmann/TinyH264 . TJpg_Decoder handles JPEG decoding. See https://github.com/Bodmer/TJpg_Decoder .

## Display and navigation

Screens are composed in RGB565 sprites, with reusable strips on memory-constrained boards. Back returns to the previous screen or parent folder.

## SD and audio

Settings creates /Music, /epub, /Documents, /Pictures /Games and /Videos without replacing files. Music runs on a separate task with an adjustable gain limit.

## Build and install

Use Arduino IDE with ESP32 core 3.3.3, Adafruit ST7735 and ST7789 Library, Adafruit GFX Library, ESP8266Audio, TJpg_Decoder and TinyH264. Select ESP32 Dev Module and open CydHome/CydHome.ino. The GitHub workflow installs the libraries automatically.

Use desktop Chrome or Edge and a USB data cable for web flash. Installation replaces current firmware. Back up needed data first. Calibrate touch on first boot. This build targets the ST7789 2USB revision. Physical display, media and audio testing is still needed.
