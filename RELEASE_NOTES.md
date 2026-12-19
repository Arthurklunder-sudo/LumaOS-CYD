# LumaOS-CYD v0.7.0 — Foto en Video

- Fotogalerij voor baseline JPG/JPEG en ongecomprimeerde 24-bit BMP op de SD-kaart.
- Experimentele MP4-speler voor H.264 Baseline (CAVLC), maximaal 176 × 144 en één referentiebeeld.
- Video heeft pauze en opnieuw starten. De eerste versie speelt geen videogeluid af.
- Open bestanden ook rechtstreeks vanuit Bestanden.
- Foto's in /Pictures en video's in /Videos verschijnen in de betreffende bibliotheek. Bestanden in de SD-hoofdmap worden ook getoond.

Gebruik voor video een MP4 met avc1, gewone (niet-gefragmenteerde) sampletabellen en zonder B-frames. Andere H.264-profielen, grote video’s en HEVC worden niet ondersteund. Zie README voor een omzetvoorbeeld.

[Webflash](https://arthurklunder-sudo.github.io/LumaOS-CYD/?v=0.7.0)

Experimenteel voor ESP32-2432S028 2USB ST7789. Fysieke tests blijven nodig. Flashen vervangt de bestaande firmware.
