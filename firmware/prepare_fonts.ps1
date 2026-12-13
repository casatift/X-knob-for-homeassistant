param(
    [switch]$Force,
    [string]$Python = "python"
)

$ErrorActionPreference = "Stop"
$assetsDir = Join-Path $PSScriptRoot "assets"
if (-not (Test-Path $assetsDir)) {
    New-Item -ItemType Directory -Force -Path $assetsDir | Out-Null
}

$winFonts = Join-Path $env:WINDIR "Fonts"

# 1. Copy Bahnschrift (DIN industrial digits)
$bahnDst = Join-Path $assetsDir "bahnschrift.ttf"
if ((Test-Path $bahnDst) -and (-not $Force)) {
    Write-Host "[SKIP] bahnschrift.ttf already exists." -ForegroundColor DarkGray
} else {
    $bahnSrc = Join-Path $winFonts "bahnschrift.ttf"
    if (Test-Path $bahnSrc) {
        Copy-Item -Path $bahnSrc -Destination $bahnDst -Force
        Write-Host "[OK]   Copied bahnschrift.ttf from Windows Fonts." -ForegroundColor Green
    } else {
        Write-Warning "bahnschrift.ttf not found in $winFonts. Please place it manually in $assetsDir."
    }
}

# 2. Extract Microsoft YaHei (msyh.ttf) from Windows msyh.ttc (ESPHome requires .ttf, not .ttc)
$msyhDst = Join-Path $assetsDir "msyh.ttf"
if ((Test-Path $msyhDst) -and (-not $Force)) {
    Write-Host "[SKIP] msyh.ttf already exists." -ForegroundColor DarkGray
} else {
    $msyhSrc = Join-Path $winFonts "msyh.ttc"
    if (Test-Path $msyhSrc) {
        Write-Host "[CONV] Extracting msyh.ttf from $msyhSrc ..." -ForegroundColor Cyan
        $pyCode = @"
import struct, sys
src, dst = sys.argv[1], sys.argv[2]
data = open(src, 'rb').read()
assert data[:4] == b'ttcf', 'Not a TTC file'
off = struct.unpack('>I', data[12:16])[0]
sfnt, num_tables, sr, es, rshift = struct.unpack('>IHHHH', data[off:off+12])
recs = [struct.unpack('>4sIII', data[off+12+i*16:off+28+i*16]) for i in range(num_tables)]
out = bytearray(struct.pack('>IHHHH', sfnt, num_tables, sr, es, rshift))
new_off = 12 + num_tables * 16
blobs = bytearray()
for tag, csum, toff, tlen in recs:
    blob = data[toff:toff+tlen]
    pad = (4 - (tlen % 4)) % 4
    out.extend(struct.pack('>4sIII', tag, csum, new_off, tlen))
    blobs.extend(blob + b'\x00' * pad)
    new_off += tlen + pad
out.extend(blobs)
open(dst, 'wb').write(out)
"@
        & $Python -c $pyCode $msyhSrc $msyhDst
        if ($LASTEXITCODE -ne 0) { throw "Failed to extract msyh.ttf from msyh.ttc" }
        Write-Host "[OK]   Extracted $msyhDst" -ForegroundColor Green
    } else {
        Write-Warning "msyh.ttc not found in $winFonts. Please place any CN .ttf font as $msyhDst."
    }
}

# 3. Download Lucide thin-line icon font (MIT/ISC licensed)
$lucideDst = Join-Path $assetsDir "lucide.ttf"
if ((Test-Path $lucideDst) -and (-not $Force)) {
    Write-Host "[SKIP] lucide.ttf already exists." -ForegroundColor DarkGray
} else {
    $lucideUrl = "https://cdn.jsdelivr.net/npm/lucide-static@latest/font/lucide.ttf"
    Write-Host "[DOWN] Downloading lucide.ttf from jsDelivr..." -ForegroundColor Cyan
    Invoke-WebRequest -Uri $lucideUrl -OutFile $lucideDst
    Write-Host "[OK]   Saved $lucideDst" -ForegroundColor Green
}

Write-Host "`nAll font assets are ready in $assetsDir" -ForegroundColor Cyan
