# CYD Video Studio

Standalone Windows x64 converter for LumaOS-CYD v0.8.0. Drag files into the window or select them with the file picker, choose an output folder and press Start conversie. Multiple files are processed sequentially. Existing files are kept.

Output is MP4, H.264 Baseline, YUV420p, 176x144, 10 fps, one reference frame. With sound enabled it also creates an AAC track in the MP4 and a matching mono 22050 Hz PCM WAV for the CYD. Keep both files together. The picture is fitted with black bars when needed. Input support depends on the included FFmpeg build. Encrypted or damaged videos may not convert.

## Build

On 64-bit Windows with Windows PowerShell or PowerShell 7 and .NET Framework 4.x, run `./converter/build.ps1`. The script downloads the BtbN static GPL FFmpeg build and embeds it in the executable. Use `-FfmpegRoot` to supply an extracted package and `-OutputPath` to choose the executable path.

The executable includes FFmpeg license and source references, available through Licenties. FFmpeg build recipes and dependency source references are at https://github.com/BtbN/FFmpeg-Builds .
