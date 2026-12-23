# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogeocomp.
# Copies your own MAME ROM sets into the HAP's rawfile (a personal build: never share the HAP or commit the sets).
# Put them here:
#   ohos\roms\mslug.zip     (Metal Slug, MAME set mslug)
#   ohos\roms\neogeo.zip    (the board's BIOS, MAME set neogeo)
# Then:  powershell -ExecutionPolicy Bypass -File .\prepare-roms.ps1
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$src = Join-Path $root "roms"
$dst = Join-Path $root "entry\src\main\resources\rawfile\roms"
New-Item -ItemType Directory -Path $dst -Force | Out-Null
foreach ($name in @("mslug.zip", "neogeo.zip")) {
    $from = Join-Path $src $name
    if (-not (Test-Path -LiteralPath $from)) {
        Write-Error "missing $from (put your own MAME sets there)"
        exit 1
    }
    Copy-Item -LiteralPath $from -Destination (Join-Path $dst $name) -Force
    Write-Host "copied $name"
}
Write-Host "ROM sets are in $dst (packaged into the HAP; keep it private)"
