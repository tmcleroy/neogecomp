# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogeocomp.
param(
    [switch]$Roms,
    [switch]$Run,
    [string]$Device = ""
)

# Builds the HarmonyOS HAP (all games' facts; Metal Slug is built in), optionally copying your built-in ROM sets into
# the rawfile first and installing/launching it. Personal build: the ROM sets in ohos\roms stay private and are never
# committed.
#
#   .\build.ps1 -Roms -Run -Device 127.0.0.1:5555
#
# Signing: configure it once in DevEco Studio (File > Project Structure > Signing Configs > Automatically generate
# signature). The checked-in build-profile uses a personal debug profile for bundle com.example.myapplication; a real
# device may need its own auto-generated signature.
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path

if ($Roms) {
    & powershell -ExecutionPolicy Bypass -File (Join-Path $root "prepare-roms.ps1")
}

Push-Location $root
try {
    devecocli build
    if ($Run) {
        if ($Device -ne "") {
            devecocli run --skip-build --device $Device
        } else {
            devecocli run --skip-build
        }
    }
} finally {
    Pop-Location
}
