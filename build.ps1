# Build a mod DLL, optionally install into the game. Usage: .\build.ps1 [-Mod MSFleet] [-Install]
param(
    [ValidateSet('MSFleet')][string]$Mod = 'MSFleet',
    [switch]$Install
)
$ErrorActionPreference = 'Continue'  # native tools write warnings to stderr; failures are checked via exit codes below
$src  = $PSScriptRoot                  # source = this checkout (worktree or master)
$deps = $env:MS_MODS_ROOT   # backups root, only needed for -Install
$re   = $env:MS_UE4SS_ROOT   # must be a UE4SS v4 tree
if (-not $re) { throw 'set MS_UE4SS_ROOT (RE-UE4SS v4 tree)' }
if ($Install -and (-not $env:MS_MODS_ROOT)) { throw 'set MS_MODS_ROOT (backups root) for -Install' }
if ($Install -and (-not $env:MS_GAME_DIR)) { throw 'set MS_GAME_DIR (<game>\Windows\MainSequence) for -Install' }
# UE4SS v4 gate: mods built here must come from a v4 tree (3.0.1 headers give DLLs v4 cannot load)
$ueTag = (git -C $re describe --tags --exact-match 2>$null)
if ("$ueTag" -notmatch '^v[4-9]\.') { throw "UE4SS tree '$re' is not a v4 tag (got '$ueTag'). Run scripts\setup-ue4ss-v4.ps1 or set MS_UE4SS_ROOT to a v4 tree." }
$bt   = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools'
$gameDir = $env:MS_GAME_DIR   # only needed for -Install
$game = "$gameDir\Binaries\Win64\ue4ss\Mods\$Mod\dlls"
$utf8 = New-Object System.Text.UTF8Encoding $false

# build compiles from the mirror, so sync the source first (sources + CMakeLists when the repo has one)
$mirror = "$re\cppmods\$Mod"
New-Item -ItemType Directory -Force $mirror | Out-Null
Get-ChildItem "$src\mods\$Mod" -File | Where-Object { $_.Extension -in '.cpp', '.hpp', '.h', '.txt' } | Copy-Item -Destination $mirror -Force
# Fleet calls ShipControl through its C ABI header (mb_shipctl.hpp includes sc_api.h).
# ShipControl is the pinned submodule external\ShipControl (tag in deps.lock); its headers are copied here.
if ($Mod -eq 'MSFleet') {
    foreach ($f in 'sc_api.h', 'sc_logic_path.hpp', 'sc_logic_steer.hpp', 'sc_logic_bubble.hpp', 'sc_flight_abi.h') {
        if (-not (Test-Path "$src\external\ShipControl\$f")) { throw "external\ShipControl is not initialised: run git submodule update --init" }
    }
    # the checkout must be the commit deps.lock pins, so -Install never writes requires= from an unpinned submodule
    $lock = @{}
    foreach ($l in Get-Content "$src\deps.lock") { if ($l -match '^\s*([^=#\s]+)\s*=\s*(.*?)\s*$') { $lock[$Matches[1]] = $Matches[2] } }
    $pin = $lock['shipcontrol_commit']
    $scHead = "$(git -C "$src\external\ShipControl" rev-parse HEAD 2>$null)".Trim()   # no Select-Object -First: it closes the pipe early and leaves a non-zero git exit code
    if (-not $scHead -or $scHead -ne "$pin".Trim()) { throw "external\ShipControl is at $scHead, deps.lock pins ${pin}: run git submodule update --init" }
    Copy-Item "$src\external\ShipControl\sc_api.h" -Destination $mirror -Force
    Copy-Item "$src\external\ShipControl\sc_logic_path.hpp" -Destination $mirror -Force   # mb_logic.hpp includes the path/warp geometry
    Copy-Item "$src\external\ShipControl\sc_logic_steer.hpp" -Destination $mirror -Force  # mb_logic.hpp includes the approach/low-power rules
    Copy-Item "$src\external\ShipControl\sc_logic_bubble.hpp" -Destination $mirror -Force  # mb_logic.hpp includes the bubble ladder rules (SC3-C)
    Copy-Item "$src\external\ShipControl\sc_flight_abi.h" -Destination $mirror -Force     # MsFlight ABI copy (SC6-D3a), mining reads flights through it
}

# Fleet is not in the mirror's cppmods\CMakeLists.txt yet: add once, before MSCore
if ($Mod -eq 'MSFleet') {
    $cm = "$re\cppmods\CMakeLists.txt"
    $cmTxt = Get-Content $cm -Raw
    if ($cmTxt -notmatch "add_subdirectory\(`"$Mod`"\)") {
        if ($cmTxt -notmatch 'add_subdirectory\("MSCore"\)') { throw "add_subdirectory(MSCore) not found in cppmods\CMakeLists.txt" }
        $cmTxt = $cmTxt -replace '(add_subdirectory\("MSCore"\)\r?\n)', "add_subdirectory(`"$Mod`")`n`$1"
        [IO.File]::WriteAllText($cm, $cmTxt, $utf8)
        "Added add_subdirectory($Mod) to cppmods\CMakeLists.txt"
    }
}

# load the VS environment into this session
cmd /c "`"$bt\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>nul && set" | ForEach-Object {
    if ($_ -match '^([^=]+)=(.*)$') { Set-Item "env:$($Matches[1])" $Matches[2] }
}
$env:PATH = "$bt\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;$bt\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;$env:PATH"

Set-Location $re
cmake --build build --target $Mod
if ($LASTEXITCODE -ne 0) { throw "BUILD FAILED" }

$dll = "$re\build\Game__Shipping__Win64\bin\$Mod.dll"
$f = Get-Item $dll
"{0}  {1:N0} B  {2}" -f $f.Name, $f.Length, $f.LastWriteTime
if ((Get-Date) - $f.LastWriteTime -gt [TimeSpan]::FromMinutes(5)) { Write-Warning "DLL is older than 5 min - build may be stale" }

if ($Install) {
    if (Get-Process -Name 'MainSequence*' -ErrorAction SilentlyContinue) { throw "Game is running - close it first" }
    $bkTag = "$Mod-main"
    $bk = "$deps\build\backups\$bkTag.$(Get-Date -f yyyyMMdd-HHmmss).dll"
    New-Item -ItemType Directory -Force $game | Out-Null
    if (Test-Path "$game\main.dll") { Copy-Item "$game\main.dll" $bk }
    Copy-Item $dll "$game\main.dll" -Force
    # mscore.mod (manager Installed column) + MSCore install list (lets the manager Remove this mod)
    $verFile = Get-ChildItem "$src\mods\$Mod\*version*.hpp" | Select-Object -First 1
    $vh = Get-Content $verFile.FullName -Raw
    if ($vh -notmatch 'kVersion\s*=\s*"([^"]+)"') { throw "kVersion not found in $($verFile.Name)" }
    $ver = $Matches[1]
    $modDir = Split-Path $game -Parent
    $repo = 'xxalex3xx97/MSFleet'
    # Fleet needs ShipControl at the version it was built against (external\ShipControl\sc_version.hpp, pinned by deps.lock)
    $scH = Get-Content "$src\external\ShipControl\sc_version.hpp" -Raw
    if ($scH -notmatch 'kVersion\s*=\s*"([^"]+)"') { throw "kVersion not found in external\ShipControl\sc_version.hpp" }
    # MSCore 0.9.4 (released, native API 29; Fleet needs API 25 + rock registry API 16, and the 0.9.3 rock-registry world fix). msc_loader.hpp parse_deps: one requires= line, entries comma-separated, each owner/repo@x.y.z
    $req = "requires=xxalex3xx97/ShipControl@$($Matches[1]),xxalex3xx97/MSCore@0.10.1`n"
    [IO.File]::WriteAllText("$modDir\mscore.mod", "name=$Mod`nrepo=$repo`nversion=$ver`n$req", $utf8)
    if (-not (Test-Path "$modDir\enabled.txt")) { [IO.File]::WriteAllText("$modDir\enabled.txt", '', $utf8) }
    $files = @("Mods/$Mod/dlls/main.dll", "Mods/$Mod/mscore.mod")
    if (Test-Path "$modDir\enabled.txt") { $files += "Mods/$Mod/enabled.txt" }
    # FleetUI (Lua window) + its pak belong to Fleet: list them so the manager Remove deletes everything. No debug_probes.txt, *.ini, *.log.
    $uiDir = Join-Path (Split-Path $modDir -Parent) 'FleetUI'
    if (Test-Path $uiDir) {
        $ub = (Resolve-Path $uiDir).Path.TrimEnd('\') + '\'
        Get-ChildItem $uiDir -Recurse -File | Where-Object { $_.Extension -notin '.ini', '.log' -and $_.Name -ne 'debug_probes.txt' } | ForEach-Object { $files += 'Mods/FleetUI/' + $_.FullName.Substring($ub.Length).Replace('\', '/') }
    }
    if (Test-Path "$gameDir\Content\Paks") { Get-ChildItem "$gameDir\Content\Paks" -File -Filter 'pakchunk103-FleetUI_P.*' | ForEach-Object { $files += "Paks/$($_.Name)" } }
    $ilDir = "$gameDir\Binaries\Win64\ue4ss\Mods\MSCore\installed"
    New-Item -ItemType Directory -Force $ilDir | Out-Null
    [IO.File]::WriteAllText("$ilDir\$Mod.txt", "$ver`n" + (($files | Sort-Object) -join "`n") + "`n", $utf8)
    # Fleet coexists with the standalone mining mod: it never touches that mod's files. Data move (optional): scripts\migrate-data.ps1
    "Installed. Backup: $bk"
}
