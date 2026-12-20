param(
  [string]$FfmpegRoot = "",
  [string]$OutputPath = ""
)
$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
$build = Join-Path $repo ("work\converter-build-" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $build -Force | Out-Null
if (!$OutputPath) { $OutputPath = Join-Path $build "Cyd-Video-Studio.exe" }
if (!$FfmpegRoot) {
  $url = "https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-n8.1-latest-win64-gpl-8.1.zip"
  $zip = Join-Path $build "ffmpeg.zip"
  Invoke-WebRequest -Uri $url -OutFile $zip
  Expand-Archive -LiteralPath $zip -DestinationPath $build
  $exe = Get-ChildItem -LiteralPath $build -Filter ffmpeg.exe -Recurse | Select-Object -First 1
  if (!$exe) { throw "FFmpeg ontbreekt in het pakket." }
  $FfmpegRoot = Split-Path (Split-Path $exe.FullName -Parent) -Parent
}
$ffmpeg = Join-Path $FfmpegRoot "bin\ffmpeg.exe"
$license = Join-Path $FfmpegRoot "LICENSE.txt"
if (!(Test-Path $ffmpeg) -or !(Test-Path $license)) { throw "Ongeldig FFmpeg-pakket." }
$version = (& $ffmpeg -version | Select-Object -First 1)
$revision = [regex]::Match($version, "-g([0-9a-f]{7,})").Groups[1].Value
$sourceUrl = "https://github.com/FFmpeg/FFmpeg"
if ($revision) { $sourceUrl += "/tree/" + $revision }
$notice = Join-Path $build "ffmpeg-source.txt"
@"
CYD Video Studio
$version

FFmpeg is distributed under GPL version 3 in this build.
FFmpeg source: $sourceUrl
Build recipes and dependency source references: https://github.com/BtbN/FFmpeg-Builds
x264 source: https://code.videolan.org/videolan/x264
CYD Video Studio source: https://github.com/Arthurklunder-sudo/LumaOS-CYD/tree/main/converter
"@ | Set-Content -LiteralPath $notice -Encoding UTF8

Add-Type -AssemblyName System.Drawing
$bmp = New-Object System.Drawing.Bitmap 64,64
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$g.Clear([System.Drawing.Color]::FromArgb(17,21,34))
$brush = New-Object System.Drawing.Drawing2D.LinearGradientBrush ([System.Drawing.Rectangle]::new(4,4,56,56)),([System.Drawing.Color]::FromArgb(140,173,255)),([System.Drawing.Color]::FromArgb(84,215,201)),45
$g.FillEllipse($brush,4,4,56,56)
$points = [System.Drawing.Point[]]@((New-Object System.Drawing.Point 25,19),(New-Object System.Drawing.Point 25,45),(New-Object System.Drawing.Point 46,32))
$dark = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(17,21,34))
$g.FillPolygon($dark,$points)
$icon = [System.Drawing.Icon]::FromHandle($bmp.GetHicon())
$iconPath = Join-Path $build "studio.ico"
$stream = [System.IO.File]::Create($iconPath)
$icon.Save($stream);$stream.Dispose()
$icon.Dispose();$dark.Dispose();$brush.Dispose();$g.Dispose();$bmp.Dispose()

$csc = Join-Path $env:WINDIR "Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$source = Join-Path $PSScriptRoot "CydVideoStudio.cs"
$argsList = @("/nologo","/target:winexe","/platform:x64","/optimize+",
  "/r:System.Windows.Forms.dll","/r:System.Drawing.dll",
  "/win32icon:$iconPath","/out:$OutputPath",
  "/resource:$ffmpeg,CydConverter.ffmpeg.exe",
  "/resource:$license,CydConverter.ffmpeg-license.txt",
  "/resource:$notice,CydConverter.ffmpeg-source.txt",$source)
& $csc @argsList
if ($LASTEXITCODE -ne 0) { throw "Compilatie mislukt." }
Write-Host "Gemaakt: $OutputPath"
