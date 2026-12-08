# Build the manager-format Fleet release (zip + manifest.txt) by calling scripts\release-mod.ps1.
# Usage: .\scripts\package.ps1 [-OutDir dist\release] [-Dll <MSFleet.dll>] [-ListOnly]
# WHAT: packs MSFleet (DLL + empty enabled.txt) and FleetUI (enabled.txt, Lua Scripts, pakchunk103 pak/ucas/utoc) as Mods/... and Paks/... zip paths.
#       Version = kVersion in mods\MSFleet\mb_version.hpp; requires = ShipControl@<kVersion of external\ShipControl\sc_version.hpp> + MSCore@0.10.2.
#       mscore.mod and manifest.txt are written by release-mod.ps1.
# -ListOnly: skip every source/DLL/pak check, print the planned zip paths ("FILE <path>") and the requires line ("REQUIRES <list>"), exit 0.
# DEPENDS ON: the built MSFleet.dll (build.ps1 -Mod MSFleet; default path needs env MS_UE4SS_ROOT = RE-UE4SS v4 tree or pass -Dll),
#             the FleetUI pak (ue\MiningUnitUI\build\out-fleet, from scripts\pack_fleet.ps1), mods\FleetUI, external\ShipControl.
# USED BY: manual release step. Output dist\ is git-ignored; never commit zips.
param(
    [string]$Dll = $(if ($env:MS_UE4SS_ROOT) { "$env:MS_UE4SS_ROOT\build\Game__Shipping__Win64\bin\MSFleet.dll" } else { '' }),
    [string]$UiPakDir = (Join-Path (Split-Path -Parent $PSScriptRoot) 'ue\MiningUnitUI\build\out-fleet'),
    [string]$OutDir = (Join-Path (Split-Path -Parent $PSScriptRoot) 'dist\release'),
    [switch]$ListOnly
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

function Read-Ver($path) {
    $t = Get-Content -LiteralPath $path -Raw
    if ($t -notmatch 'kVersion\s*=\s*"([^"]+)"') { throw "kVersion not found in $path" }
    $Matches[1]
}
$Version = Read-Ver (Join-Path $root 'mods\MSFleet\mb_version.hpp')
$sc = Read-Ver (Join-Path $root 'external\ShipControl\sc_version.hpp')   # same source as build.ps1
$requires = @("xxalex3xx97/ShipControl@$sc", 'xxalex3xx97/MSCore@0.10.2')
$exts = 'pak', 'ucas', 'utoc'
$scripts = @(Get-ChildItem -LiteralPath (Join-Path $root 'mods\FleetUI\Scripts') -File | Sort-Object Name)

if ($ListOnly) {
    'Mods/MSFleet/dlls/main.dll', 'Mods/MSFleet/enabled.txt', 'Mods/FleetUI/enabled.txt' | ForEach-Object { "FILE $_" }
    $scripts | ForEach-Object { "FILE Mods/FleetUI/Scripts/$($_.Name)" }
    $exts | ForEach-Object { "FILE Paks/pakchunk103-FleetUI_P.$_" }
    "REQUIRES $($requires -join ',')"
    exit 0
}

function Require($p) { if (-not (Test-Path -LiteralPath $p)) { throw "missing source: $p" } }

# ---- sources must exist ----
if (-not $Dll) { throw 'set MS_UE4SS_ROOT (RE-UE4SS v4 tree) or pass -Dll' }
Require $Dll
foreach ($e in $exts) { Require (Join-Path $UiPakDir "pakchunk103-FleetUI_P.$e") }
Require (Join-Path $root 'mods\FleetUI\enabled.txt')

# ---- DLL checks: warn when stale, must carry the version text ----
$dllItem = Get-Item -LiteralPath $Dll
if ((Get-Date) - $dllItem.LastWriteTime -gt [TimeSpan]::FromMinutes(5)) { Write-Warning "DLL is older than 5 min - rebuild with build.ps1 first" }
$ascii = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($dllItem.FullName))
if ($ascii -notmatch [regex]::Escape($Version)) { throw "DLL does not contain version text '$Version' (kVersion in mb_version.hpp)" }

# ---- pack ----
$files = @("$($dllItem.FullName)=Mods/MSFleet/dlls/main.dll", "$(Join-Path $root 'mods\FleetUI\enabled.txt')=Mods/FleetUI/enabled.txt")
$files += $scripts | ForEach-Object { "$($_.FullName)=Mods/FleetUI/Scripts/$($_.Name)" }
$files += $exts | ForEach-Object { "$(Join-Path $UiPakDir "pakchunk103-FleetUI_P.$_")=Paks/pakchunk103-FleetUI_P.$_" }
& (Join-Path $PSScriptRoot 'release-mod.ps1') -Name MSFleet -Repo xxalex3xx97/MSFleet -Version $Version -Files $files -Empty @('Mods/MSFleet/enabled.txt') -Requires $requires -OutDir $OutDir
