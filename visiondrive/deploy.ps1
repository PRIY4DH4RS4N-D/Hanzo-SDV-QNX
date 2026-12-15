param(
    [Parameter(Mandatory)][ValidatePattern('^[A-Za-z0-9_.-]+@[A-Za-z0-9_.-]+$')][string]$Target,
    [Parameter(Mandatory)][string]$Video,
    [ValidateSet('visiondrive', 'visiondrive/real-road')][string]$RemoteFolder = 'visiondrive'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$inputs = @(
    (Join-Path $root 'build/visiondrive/visiondrive'),
    (Join-Path $root 'build/visiondrive/model/detect.tflite'),
    (Resolve-Path -LiteralPath $Video).Path
)
foreach ($file in $inputs) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
        throw "Missing required file: $file"
    }
}

$sshOpts = @('-m', 'hmac-sha2-256', '-o', 'ConnectTimeout=10')
$scpOpts = @('-o', 'MACs=hmac-sha2-256', '-o', 'ConnectTimeout=10')

ssh @sshOpts $Target ('mkdir -p "$HOME/{0}/cockpit"' -f $RemoteFolder)
if ($LASTEXITCODE) { throw 'Unable to connect to the Raspberry Pi 4 over SSH' }

scp @scpOpts $inputs[0] $inputs[1] (Join-Path $PSScriptRoot 'run-road.sh') "${Target}:~/$RemoteFolder/"
if ($LASTEXITCODE) { throw 'VisionDrive binary/model transfer failed' }

scp @scpOpts $inputs[2] "${Target}:~/$RemoteFolder/road.mp4"
if ($LASTEXITCODE) { throw 'Road video transfer failed' }
$animations = @{'hanzo-hd.rgb'=97320960; 'road-coupe.rgba'=4420000; 'flank.rgb'=46006272; 'tail.rgb'=46006272}
foreach ($name in $animations.Keys) {
    $asset = Join-Path $root "assets/studio/$name"
    if ((Get-Item $asset).Length -ne $animations[$name]) { throw "Incomplete Blender animation $name" }
    scp @scpOpts $asset "${Target}:~/$RemoteFolder/"
    if ($LASTEXITCODE) { throw 'Blender animation transfer failed' }
}

$bundle = Get-ChildItem -LiteralPath (Join-Path $root 'build/cockpit') -File | Where-Object { $_.Name -in @('corex-service','corex-cockpit','run-cockpit.sh','Barlow-OFL.txt') } | Select-Object -ExpandProperty FullName
scp @scpOpts @bundle "${Target}:~/$RemoteFolder/cockpit/"
if ($LASTEXITCODE) { throw 'HANZO cockpit transfer failed' }

ssh @sshOpts $Target ('cd "$HOME/{0}" && chmod 755 visiondrive cockpit/corex-cockpit cockpit/corex-service' -f $RemoteFolder)
if ($LASTEXITCODE) { throw 'Failed to set executable permissions on Pi' }

Write-Host "Deployed VisionDrive + HANZO SDV cockpit to ${Target}:~/$RemoteFolder/"
