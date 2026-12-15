param([string]$FFmpeg = 'ffmpeg')

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root 'build/visiondrive'
New-Item -ItemType Directory -Force $out | Out-Null
$name = '2020-04-16_%EC%9B%90%EC%A3%BC%EC%8B%9C_%EB%8F%84%EB%A1%9C%EC%A3%BC%ED%96%89.webm'
$source = "https://upload.wikimedia.org/wikipedia/commons/transcoded/c/c3/$name/$name.240p.vp9.webm"
$webm = Join-Path $out 'wonju-240.webm'
$mp4 = Join-Path $out 'wonju-road.mp4'
curl.exe --fail --location --retry 2 --output $webm $source
if ($LASTEXITCODE) { throw 'Wonju source download failed' }
& $FFmpeg -nostdin -v error -y -i $webm -an -c:v libx264 -preset fast -crf 20 -pix_fmt yuv420p -movflags +faststart $mp4
if ($LASTEXITCODE) { throw 'Road video conversion failed' }
Get-Item $mp4
