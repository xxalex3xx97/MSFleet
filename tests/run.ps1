# Run every unit/static check (no game needed). Usage: .\tests\run.ps1
# Steps: test_logic.exe, run_compat.ps1, test_asset_refs.py, test_standalone_clean.py, test_fleet_ui.py, test_deps.py, test_package.py, test_fleet_stale.py, test_fleet_subwin.py, test_fleet_devwin.py, Lua syntax (luac -p), test_fleet_registry.exe, test_fleet_actions.exe, test_combat.exe, test_defend.exe, test_pool.exe, test_poollearn.exe, test_shipcfg.exe, test_fleetcfg.exe, test_logdir.exe, test_publish.exe.
# Exit code 0 = no FAIL (SKIP is allowed), non-zero = at least one step FAILED.
$ErrorActionPreference = 'Continue'
Set-Location (Split-Path -Parent $PSScriptRoot)
$bt = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools'  # same MSVC as build.ps1
$luaRoot = if ($env:MS_MODS_ROOT) { $env:MS_MODS_ROOT } else { 'F:\MSDemoMods' }
$luaSrc = "$luaRoot\build\RE-UE4SS\deps\first\LuaRaw\src"         # Lua sources for luac fallback

New-Item -ItemType Directory -Force tests\out | Out-Null
$rows = @()

function Add-Row($name, $status, $detail) {
    $script:rows += [pscustomobject]@{ Step = $name; Status = $status; Detail = $detail }
}

# ---- 1. test_logic.exe (mb_logic.hpp, mb_math.hpp) ----
Write-Host "== test_logic" -ForegroundColor Cyan
if (-not (Test-Path external\ShipControl\sc_logic_path.hpp)) {
    Write-Host 'external\ShipControl is not initialised: run git submodule update --init' -ForegroundColor Red
    Add-Row 'test_logic' 'FAIL' 'external\ShipControl not initialised'
} else {
cmd /c "`"$bt\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>nul && set" | ForEach-Object {
    if ($_ -match '^([^=]+)=(.*)$') { Set-Item "env:$($Matches[1])" $Matches[2] }
}
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet /I external\ShipControl tests\test_logic.cpp /Fe:tests\out\test_logic.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_logic' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_logic.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_logic: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_logic' 'PASS' $line } else { Add-Row 'test_logic' 'FAIL' $line }
}
}

# ---- 2. compat checks (pattern + compat gate) ----
Write-Host "== run_compat" -ForegroundColor Cyan
& .\tests\run_compat.ps1
if ($LASTEXITCODE -eq 0) { Add-Row 'run_compat' 'PASS' 'ALL PASS' } else { Add-Row 'run_compat' 'FAIL' "exit $LASTEXITCODE" }

# ---- 3. python tests ----
$py = (Get-Command python -ErrorAction SilentlyContinue)
function Run-Py($step, $script) {
    Write-Host "== $step" -ForegroundColor Cyan
    if (-not $py) { Add-Row $step 'SKIP' 'python not on PATH'; return }
    $out = & python -I $script 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $ok = @($out | Where-Object { $_ -match '^ok ' }).Count
    $bad = @($out | Where-Object { $_ -match '^FAIL ' }).Count
    $detail = "$ok passed, $bad failed"
    if ($LASTEXITCODE -eq 0) { Add-Row $step 'PASS' $detail } else { Add-Row $step 'FAIL' $detail }
}
Run-Py 'test_asset_refs' 'tests\test_asset_refs.py'
Run-Py 'test_standalone_clean' 'tests\test_standalone_clean.py'
Run-Py 'test_fleet_ui' 'tests\test_fleet_ui.py'
Run-Py 'test_deps' 'tests\test_deps.py'
Run-Py 'test_package' 'tests\test_package.py'
Run-Py 'test_fleet_stale' 'tests\test_fleet_stale.py'
Run-Py 'test_fleet_rename' 'tests\test_fleet_rename.py'
Run-Py 'test_fleet_state' 'tests\test_fleet_state.py'
Run-Py 'test_fleet_nativepub' 'tests\test_fleet_nativepub.py'
Run-Py 'test_fleet_stations' 'tests\test_fleet_stations.py'
Run-Py 'test_fleet_docks' 'tests\test_fleet_docks.py'
Run-Py 'test_fleet_dockfilter' 'tests\test_fleet_dockfilter.py'
Run-Py 'test_fleet_dockedit' 'tests\test_fleet_dockedit.py'
Run-Py 'test_fleet_pooldef' 'tests\test_fleet_pooldef.py'
Run-Py 'test_fleet_jobs' 'tests\test_fleet_jobs.py'
Run-Py 'test_fleet_rgroups' 'tests\test_fleet_rgroups.py'
Run-Py 'test_fleet_clean' 'tests\test_fleet_clean.py'
Run-Py 'test_fleet_groups' 'tests\test_fleet_groups.py'
Run-Py 'test_fleet_shiptags' 'tests\test_fleet_shiptags.py'
Run-Py 'test_fleet_shipnames' 'tests\test_fleet_shipnames.py'
Run-Py 'test_fleet_danger' 'tests\test_fleet_danger.py'
Run-Py 'test_fleet_sscan' 'tests\test_fleet_sscan.py'
Run-Py 'test_fleet_shipcfg' 'tests\test_fleet_shipcfg.py'
Run-Py 'test_fleet_paintretry' 'tests\test_fleet_paintretry.py'
Run-Py 'test_fleet_shipset_model' 'tests\test_fleet_shipset_model.py'
Run-Py 'test_fleet_shipset_names' 'tests\test_fleet_shipset_names.py'
Run-Py 'test_fleet_shipset_ui' 'tests\test_fleet_shipset_ui.py'
Run-Py 'test_fleet_fuelbox' 'tests\test_fleet_fuelbox.py'
Run-Py 'test_fleet_subwin' 'tests\test_fleet_subwin.py'
# dev settings window: widget manifest, builder drift guard, dev_win.lua fake test, cog fallback source checks
Run-Py 'test_fleet_devwin' 'tests\test_fleet_devwin.py'
Run-Py 'test_fleet_shipwin' 'tests\test_fleet_shipwin.py'
Run-Py 'test_fleet_badge' 'tests\test_fleet_badge.py'
Run-Py 'test_fleet_btn_fit' 'tests\test_fleet_btn_fit.py'
Run-Py 'test_fleet_legacy_json' 'tests\test_fleet_legacy_json.py'
Run-Py 'test_fleet_selftest_engine' 'tests\test_fleet_selftest_engine.py'
Run-Py 'test_fleet_selftest_safe' 'tests\test_fleet_selftest_safe.py'
Run-Py 'test_fleet_selftest_move' 'tests\test_fleet_selftest_move.py'
Run-Py 'test_fleet_selftest_risky' 'tests\test_fleet_selftest_risky.py'
Run-Py 'test_fleet_selftest_ui' 'tests\test_fleet_selftest_ui.py'

# ---- 4. Lua syntax (luac -p) ----
Write-Host "== lua syntax" -ForegroundColor Cyan
$luac = $null
$luaExe = $null
$cmdLuac = Get-Command luac -ErrorAction SilentlyContinue
$cmdLua = Get-Command lua -ErrorAction SilentlyContinue
if ($cmdLuac) { $luac = $cmdLuac.Source }
elseif ($cmdLua) { $luaExe = $cmdLua.Source }
elseif (Test-Path "$luaSrc\lvm.c") {
    # build luac.exe from the RE-UE4SS Lua sources (every .c except lua.c)
    New-Item -ItemType Directory -Force tests\out\luac | Out-Null
    $srcs = Get-ChildItem "$luaSrc\*.c" | Where-Object { $_.Name -ne 'lua.c' } | ForEach-Object { $_.FullName }
    cl /nologo /O2 /MD /W0 /I $luaSrc /I "$luaSrc\..\include" $srcs /Fe:tests\out\luac.exe /Fo:tests\out\luac\ | Out-Null
    if ($LASTEXITCODE -eq 0 -and (Test-Path tests\out\luac.exe)) { $luac = (Resolve-Path tests\out\luac.exe).Path }
    else { Write-Host "luac build failed (see cl output: run cl by hand with /I $luaSrc)" }
}

$luaFiles = @(Get-ChildItem -Recurse -Filter *.lua mods, ue | Where-Object { $_.FullName -notmatch '\\(build|out)\\' } | ForEach-Object { $_.FullName })
if ($luaFiles.Count -eq 0) {
    Add-Row 'lua_syntax' 'SKIP' 'no .lua files found'
} elseif (-not ($luac -or $luaExe)) {
    Add-Row 'lua_syntax' 'SKIP' 'no luac/lua on PATH and LuaRaw build failed or sources missing'
} else {
    $bad = 0
    foreach ($f in $luaFiles) {
        if ($luac) { & $luac -p $f 2>&1 | ForEach-Object { Write-Host $_ }; $rc = $LASTEXITCODE }
        else { & $luaExe -e "local f,e=loadfile(arg[1]) if not f then print(e) os.exit(1) end" $f 2>&1 | ForEach-Object { Write-Host $_ }; $rc = $LASTEXITCODE }
        if ($rc -ne 0) { $bad++; Write-Host "  syntax error: $f" }
    }
    $tool = if ($luac) { $luac } else { $luaExe }
    $detail = "$($luaFiles.Count - $bad) passed, $bad failed ($(Split-Path -Leaf $tool))"
    if ($bad -eq 0) { Add-Row 'lua_syntax' 'PASS' $detail } else { Add-Row 'lua_syntax' 'FAIL' $detail }
}

# ---- 9. test_fleet_registry (fleet_registry.hpp) ----
Write-Host "== test_fleet_registry" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_fleet_registry.cpp /Fe:tests\out\test_fleet_registry.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_fleet_registry' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_fleet_registry.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_fleet_registry: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_fleet_registry' 'PASS' $line } else { Add-Row 'test_fleet_registry' 'FAIL' $line }
}

# ---- 10. test_fleet_actions (mb_fleetlogic.hpp action helpers) ----
Write-Host "== test_fleet_actions" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_fleet_actions.cpp /Fe:tests\out\test_fleet_actions.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_fleet_actions' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_fleet_actions.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_fleet_actions: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_fleet_actions' 'PASS' $line } else { Add-Row 'test_fleet_actions' 'FAIL' $line }
}

# ---- 11. test_combat (mb_combat.hpp pick, aim, orbit, fire) ----
Write-Host "== test_combat" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_combat.cpp /Fe:tests\out\test_combat.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_combat' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_combat.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_combat: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_combat' 'PASS' $line } else { Add-Row 'test_combat' 'FAIL' $line }
}

# ---- 11b. test_attacked (mb_attacked.hpp decay, ladder, resume gate) ----
Write-Host "== test_attacked" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_attacked.cpp /Fe:tests\out\test_attacked.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_attacked' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_attacked.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_attacked: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_attacked' 'PASS' $line } else { Add-Row 'test_attacked' 'FAIL' $line }
}

# ---- 11c. test_haul (mb_haul.hpp convoy/route parse) ----
Write-Host "== test_haul" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_haul.cpp /Fe:tests\out\test_haul.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_haul' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_haul.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_haul: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_haul' 'PASS' $line } else { Add-Row 'test_haul' 'FAIL' $line }
}


# ---- 12. test_defend (mb_defend.hpp stance state machine) ----
Write-Host "== test_defend" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_defend.cpp /Fe:tests\out\test_defend.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_defend' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_defend.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_defend: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_defend' 'PASS' $line } else { Add-Row 'test_defend' 'FAIL' $line }
}

# ---- 12b. test_attack (mb_attack.hpp pick, state machine, parsers) ----
Write-Host "== test_attack" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_attack.cpp /Fe:tests\out\test_attack.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_attack' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_attack.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_attack: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_attack' 'PASS' $line } else { Add-Row 'test_attack' 'FAIL' $line }
}

# ---- 12b2. test_danger (mb_danger.hpp sector danger table, avoid rule, settings) ----
Write-Host "== test_danger" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_danger.cpp /Fe:tests\out\test_danger.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_danger' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_danger.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_danger: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_danger' 'PASS' $line } else { Add-Row 'test_danger' 'FAIL' $line }
}

# ---- 12b2a. test_userconfig (mb_json.hpp + mb_ucore.hpp: userConfig.json store, importer, INI text) ----
Write-Host "== test_userconfig" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet /I external\ShipControl tests\test_userconfig.cpp /Fe:tests\out\test_userconfig.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_userconfig' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_userconfig.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_userconfig: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_userconfig' 'PASS' $line } else { Add-Row 'test_userconfig' 'FAIL' $line }
}

# ---- 12b2b. test_shipcfg (mb_shipcfg.hpp JSON parse + resolve) ----
Write-Host "== test_shipcfg" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_shipcfg.cpp /Fe:tests\out\test_shipcfg.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_shipcfg' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_shipcfg.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_shipcfg: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_shipcfg' 'PASS' $line } else { Add-Row 'test_shipcfg' 'FAIL' $line }
}

# ---- 12b3. test_sscan (mb_sscan.hpp manual sector scan state machine) ----
Write-Host "== test_sscan" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_sscan.cpp /Fe:tests\out\test_sscan.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_sscan' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_sscan.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_sscan: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_sscan' 'PASS' $line } else { Add-Row 'test_sscan' 'FAIL' $line }
}

# ---- 12c. test_emergency (mb_emergency.hpp SOS queue) ----
Write-Host "== test_emergency" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_emergency.cpp /Fe:tests\out\test_emergency.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_emergency' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_emergency.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_emergency: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_emergency' 'PASS' $line } else { Add-Row 'test_emergency' 'FAIL' $line }
}

# ---- 13. test_pool (mb_pool.hpp pool logic) ----
Write-Host "== test_pool" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_pool.cpp /Fe:tests\out\test_pool.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_pool' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_pool.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_pool: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_pool' 'PASS' $line } else { Add-Row 'test_pool' 'FAIL' $line }
}

# ---- 14. test_poollearn (mb_poollearn.hpp learned-rate store) ----
Write-Host "== test_poollearn" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_poollearn.cpp /Fe:tests\out\test_poollearn.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_poollearn' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_poollearn.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_poollearn: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_poollearn' 'PASS' $line } else { Add-Row 'test_poollearn' 'FAIL' $line }
}

# ---- 15. test_unloadpass (mb_fleetlogic.hpp unload pass) ----
Write-Host "== test_unloadpass" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_unloadpass.cpp /Fe:tests\out\test_unloadpass.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_unloadpass' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_unloadpass.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_unloadpass: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_unloadpass' 'PASS' $line } else { Add-Row 'test_unloadpass' 'FAIL' $line }
}

# ---- 16a. test_logdir (mb_logdir.hpp: <dll dir>/../logs) ----
Write-Host "== test_logdir" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_logdir.cpp /Fe:tests\out\test_logdir.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_logdir' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_logdir.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_logdir: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_logdir' 'PASS' $line } else { Add-Row 'test_logdir' 'FAIL' $line }
}

# ---- 16. test_fleetcfg (mb_fleetcfg.hpp config.json flag scan, marker id, migration text) ----
Write-Host "== test_fleetcfg" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_fleetcfg.cpp /Fe:tests\out\test_fleetcfg.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_fleetcfg' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_fleetcfg.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_fleetcfg: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_fleetcfg' 'PASS' $line } else { Add-Row 'test_fleetcfg' 'FAIL' $line }
}

# ---- 16a. test_state_legacy (mb_state.hpp state_load: verified json, txt removed, mismatch/failed write/LIVE keep txt) ----
Write-Host "== test_state_legacy" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_state_legacy.cpp /Fe:tests\out\test_state_legacy.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_state_legacy' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_state_legacy.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_state_legacy: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_state_legacy' 'PASS' $line } else { Add-Row 'test_state_legacy' 'FAIL' $line }
}

# ---- 16b. test_publish (mb_publish.hpp in-memory publish, dump text, LIVE name list) ----
Write-Host "== test_publish" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_publish.cpp /Fe:tests\out\test_publish.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_publish' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_publish.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_publish: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_publish' 'PASS' $line } else { Add-Row 'test_publish' 'FAIL' $line }
}

# ---- 16c. test_selftest (mb_selftest_logic.hpp: probe seq text, st:log token, st:mark arg, log ring) ----
Write-Host "== test_selftest" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_selftest.cpp /Fe:tests\out\test_selftest.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_selftest' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_selftest.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_selftest: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_selftest' 'PASS' $line } else { Add-Row 'test_selftest' 'FAIL' $line }
}

# ---- 17. test_rows (mb_rows.hpp flat rows codec) + test_fleet_rows (rows_json.lua) ----
Write-Host "== test_rows" -ForegroundColor Cyan
cl /nologo /EHsc /std:c++17 /W3 /I mods\MSFleet tests\test_rows.cpp /Fe:tests\out\test_rows.exe /Fo:tests\out\
if ($LASTEXITCODE -ne 0) {
    Add-Row 'test_rows' 'FAIL' 'compile failed'
} else {
    $out = & .\tests\out\test_rows.exe 2>&1
    $out | ForEach-Object { Write-Host $_ }
    $line = ($out | Where-Object { $_ -match '^test_rows: ' } | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 0) { Add-Row 'test_rows' 'PASS' $line } else { Add-Row 'test_rows' 'FAIL' $line }
}
Run-Py 'test_fleet_rows' 'tests\test_fleet_rows.py'
Run-Py 'test_fleet_userconfig' 'tests\test_fleet_userconfig.py'

# ---- summary ----
Write-Host ""
Write-Host "== SUMMARY" -ForegroundColor Cyan
$rows | Format-Table -AutoSize | Out-String | Write-Host
$fails = @($rows | Where-Object { $_.Status -eq 'FAIL' }).Count
if ($fails -gt 0) { Write-Host "RESULT: $fails step(s) FAILED" -ForegroundColor Red; exit 1 }
Write-Host "RESULT: no failures (SKIP = not run)" -ForegroundColor Green
exit 0
