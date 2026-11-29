# One-time, optional: copy the old settings of the standalone mining mod into Fleet's own data folder.
# Run by the user or an installer, never by the engine. Usage: .\scripts\migrate-data.ps1 [-GameDir <...\Windows\MainSequence>]
# Copies ALL files except *.dll, and only when the destination file is absent
# AND the old folder holds no main.dll (the standalone is not installed there). Nothing is ever overwritten or deleted.
param(
    [string]$GameDir = $env:MS_GAME_DIR
)
if (-not $GameDir) { throw 'set MS_GAME_DIR (<game>\Windows\MainSequence) or pass -GameDir' }
$mods = Join-Path $GameDir 'Binaries\Win64\ue4ss\Mods'
$old = Join-Path $mods 'MiningBenchMod\dlls'
$new = Join-Path $mods 'MSFleet\dlls'
if (-not (Test-Path -LiteralPath $old)) { "Nothing to do: $old does not exist"; return }
if (Test-Path -LiteralPath (Join-Path $old 'main.dll')) { "Skipped: $old\main.dll exists (the standalone mod is installed, leave its data alone)"; return }
New-Item -ItemType Directory -Force $new | Out-Null
foreach ($src in Get-ChildItem -LiteralPath $old -File | Where-Object { $_.Extension -ne '.dll' }) {
    $f = $src.Name
    $d = Join-Path $new $f
    if (Test-Path -LiteralPath $d) { "skip $f (destination exists)"; continue }
    Copy-Item -LiteralPath $src.FullName -Destination $d
    "copied $f"
}
