param(
    [switch]$Force
)

$ErrorActionPreference = "Stop"
$assetsDir = Join-Path $PSScriptRoot "assets"
if (-not (Test-Path $assetsDir)) {
    New-Item -ItemType Directory -Force -Path $assetsDir | Out-Null
}

$winFonts = Join-Path $env:WINDIR "Fonts"
$fontMap = @{
    "Deng.ttf"        = "Deng.ttf"
    "Dengb.ttf"       = "Dengb.ttf"
    "bahnschrift.ttf" = "bahnschrift.ttf"
}

foreach ($item in $fontMap.GetEnumerator()) {
    $dst = Join-Path $assetsDir $item.Key
    if ((Test-Path $dst) -and (-not $Force)) {
        Write-Host "[SKIP] $($item.Key) already exists." -ForegroundColor DarkGray
        continue
    }
    $src = Join-Path $winFonts $item.Value
    if (-not (Test-Path $src)) {
        Write-Warning "System font not found: $src. Please provide $($item.Key) manually in $assetsDir."
        continue
    }
    Copy-Item -Path $src -Destination $dst -Force
    Write-Host "[OK]   Copied $($item.Key) from Windows Fonts." -ForegroundColor Green
}

$mdiDst = Join-Path $assetsDir "mdi.ttf"
if ((Test-Path $mdiDst) -and (-not $Force)) {
    Write-Host "[SKIP] mdi.ttf already exists." -ForegroundColor DarkGray
} else {
    $mdiUrl = "https://cdn.jsdelivr.net/npm/@mdi/font@7.4.47/fonts/materialdesignicons-webfont.ttf"
    Write-Host "[DOWN] Downloading mdi.ttf from jsDelivr..." -ForegroundColor Cyan
    Invoke-WebRequest -Uri $mdiUrl -OutFile $mdiDst
    Write-Host "[OK]   Saved $mdiDst" -ForegroundColor Green
}

Write-Host "`nAll font assets are ready in $assetsDir" -ForegroundColor Cyan
