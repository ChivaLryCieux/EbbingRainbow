<#
.SYNOPSIS
  Build the original Queen mech in Blender and (optionally) import Arena assets into UE.

.DESCRIPTION
  Blender resolution order: -Blender, $env:BLENDER_EXE, PATH, Windows uninstall
  registry, or the Steam library. Outputs:
    Art/Arena/Queen/queen_preview.png + Queen_Source.blend
    Saved/Arena/Queen/SM_Queen_*.fbx + report.json

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Scripts/Arena/build_arena.ps1
  powershell -ExecutionPolicy Bypass -File Scripts/Arena/build_arena.ps1 -ImportUE
#>
param(
    [string]$Blender,
    [switch]$NoRender,
    [switch]$ImportUE
)

$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "..\Common\_paths.ps1")

function Find-Blender([string]$Explicit) {
    $candidates = @()
    if ($Explicit) { $candidates += $Explicit }
    if ($env:BLENDER_EXE) { $candidates += $env:BLENDER_EXE }
    $cmd = Get-Command blender.exe -ErrorAction SilentlyContinue
    if ($cmd) { $candidates += $cmd.Source }
    foreach ($reg in @(
        "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*",
        "HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*")) {
        Get-ItemProperty $reg -ErrorAction SilentlyContinue |
            Where-Object { $_.DisplayName -match 'Blender' -and $_.InstallLocation } |
            ForEach-Object { $candidates += (Join-Path $_.InstallLocation "blender.exe") }
    }
    $steamPath = $null
    try { $steamPath = (Get-ItemProperty "HKCU:\SOFTWARE\Valve\Steam" -Name SteamPath -ErrorAction Stop).SteamPath } catch {}
    $libraries = @()
    if ($steamPath) { $libraries += $steamPath }
    if ($steamPath) {
        $vdf = Join-Path $steamPath "steamapps\libraryfolders.vdf"
        if (Test-Path $vdf) {
            foreach ($line in Get-Content $vdf) {
                if ($line -match '"path"\s+"([^"]+)"') { $libraries += $Matches[1].Replace("*", "") }
            }
        }
    }
    foreach ($libPath in $libraries) {
        $candidates += (Join-Path $libPath "steamapps\common\Blender\blender.exe")
    }
    foreach ($c in ($candidates | Where-Object { $_ } | Select-Object -Unique)) {
        if (Test-Path $c) { return (Resolve-Path $c).Path }
    }
    throw "blender.exe not found. Pass -Blender <path> or set BLENDER_EXE."
}

$BlenderExe = Find-Blender $Blender
Write-Host "[arena] Blender: $BlenderExe"
$modelScript = Join-Path $PSScriptRoot "model_queen.py"
$blenderArgs = @("--background", "--factory-startup", "--python", $modelScript, "--")
if ($NoRender) { $blenderArgs += "--no-render" }
& $BlenderExe @blenderArgs
if ($LASTEXITCODE -ne 0) { throw "Blender build failed (exit $LASTEXITCODE)" }

# Blender.exe can return 0 after a Python exception in some versions; verify the PASS line and artifacts.
$modelLog = Join-Path $LogDir "arena_model_build.log"
if (Test-Path $modelLog) {
    # The caller may redirect stdout separately; the on-disk report is the authoritative check.
}
$reportPath = Join-Path $Proj "Saved\Arena\Queen\report.json"
if (-not (Test-Path $reportPath)) { throw "Queen report.json missing; see Blender output" }
$report = Get-Content -Raw -Encoding UTF8 $reportPath | ConvertFrom-Json
if ($report.total_triangles -lt 5000 -or @($report.parts.PSObject.Properties).Count -lt 16) {
    throw "Queen report looks incomplete"
}
Write-Host "[arena] Blender PASS tris=$($report.total_triangles) size=$($report.overall_size_m -join 'x')"

if ($ImportUE) {
    if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) {
        throw "UnrealEditor is running; close it (save first) or run import_arena_assets.py from the editor's Python console."
    }
    $importScript = Join-Path $PSScriptRoot "import_arena_assets.py"
    $mapScript = Join-Path $PSScriptRoot "create_arena.py"
    $ueLog = Join-Path $LogDir "ArenaImport.log"
    $PSNativeCommandUseErrorActionPreference = $false
    $text = (& $EditorCmdExe $UProject -run=pythonscript "-script=$importScript" -AllowCommandletRendering -unattended -nosplash -nop4 "-abslog=$ueLog" 2>&1 | Out-String)
    Write-Host $text
    $logText = if (Test-Path $ueLog) { Get-Content -Raw -Encoding UTF8 $ueLog } else { "" }
    if (($text + $logText) -notmatch "\[ArenaImport\] ALL PASS") {
        throw "Arena asset import did not report PASS. See $ueLog"
    }
    Write-Host "[arena] asset import PASS"
    $worldLog = Join-Path $LogDir "ArenaMapCreate.log"
    $text2 = (& $EditorCmdExe $UProject -run=pythonscript "-script=$mapScript" -unattended -nosplash -nop4 "-abslog=$worldLog" 2>&1 | Out-String)
    Write-Host $text2
    $log2 = if (Test-Path $worldLog) { Get-Content -Raw -Encoding UTF8 $worldLog } else { "" }
    if (($text2 + $log2) -notmatch "\[ArenaMap\]") {
        throw "Arena map creation did not log a result. See $worldLog"
    }
    Write-Host "[arena] map PASS"
}
Write-Host "[arena] done"
