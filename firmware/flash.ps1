param(
    [string]$Port = "",
    [string]$EspHome = "esphome",
    [switch]$CompileOnly
)

$ErrorActionPreference = "Stop"
$yaml = Join-Path $PSScriptRoot "x-knob.yaml"
$assetsDir = Join-Path $PSScriptRoot "assets"

$requiredFonts = @("Deng.ttf", "Dengb.ttf", "bahnschrift.ttf", "mdi.ttf")
$missing = $requiredFonts | Where-Object { -not (Test-Path (Join-Path $assetsDir $_)) }
if ($missing.Count -gt 0) {
    Write-Host "Missing font files in ${assetsDir}: $($missing -join ', ')" -ForegroundColor Yellow
    Write-Host "Run .\firmware\prepare_fonts.ps1 first." -ForegroundColor Yellow
    exit 1
}

if ($CompileOnly) {
    Write-Host "==> Compiling X-Knob firmware..." -ForegroundColor Cyan
    & $EspHome compile $yaml
    exit $LASTEXITCODE
}

if (-not $Port) {
    $ports = [System.IO.Ports.SerialPort]::GetPortNames()
    if ($ports.Count -eq 0) {
        Write-Host "No COM port detected. Connect X-Knob via USB-C and re-run." -ForegroundColor Yellow
        exit 1
    }
    Write-Host ("Detected ports: " + ($ports -join ", "))
    $Port = $ports[0]
    Write-Host "Using port: $Port (pass -Port COMx to override)" -ForegroundColor Green
}

Write-Host "==> Compiling & uploading X-Knob firmware to $Port ..." -ForegroundColor Cyan
& $EspHome run $yaml --device $Port
