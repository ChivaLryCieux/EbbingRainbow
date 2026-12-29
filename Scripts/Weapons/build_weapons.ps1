<#
.SYNOPSIS
  Build the EbbingRainbow weapon batch in Blender (headless), optionally import into UE.

.DESCRIPTION
  Reads Art/Weapons/Recipes/*.json + Art/Weapons/weapon_palette.json, writes
  Saved/Weapons/<WeaponId>/{SM_*.fbx, anchors.json, report.json} and
  Art/Weapons/Sources/<WeaponId>.blend. See Docs/Systems/Weapon_Pipeline.md.

  Blender resolution order: -Blender param, $env:BLENDER_EXE, PATH,
  Windows uninstall registry, Steam libraryfolders (Blender Steam app).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Scripts/Weapons/build_weapons.ps1
  powershell -ExecutionPolicy Bypass -File Scripts/Weapons/build_weapons.ps1 -Only Caldera_Fault -Render
  powershell -ExecutionPolicy Bypass -File Scripts/Weapons/build_weapons.ps1 -ImportUE
#>
param(
    [string]$Blender,
    [string]$Only,
    [switch]$Render,
    [switch]$ImportUE
)

$ErrorActionPreference = "Stop"
$Proj = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path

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
    throw "blender.exe not found. Pass -Blender <path>, set BLENDER_EXE, or install Blender (Steam app works)."
}

$BlenderExe = Find-Blender $Blender
Write-Host "[build_weapons] Blender: $BlenderExe"

$modelScript = Join-Path $Proj "Scripts\Weapons\model_weapons.py"
$args = @("--background", "--factory-startup", "--python-exit-code", "1", "--python", $modelScript, "--")
if ($Only) { $args += @("--only", $Only) }
if ($Render) { $args += "--render" }
& $BlenderExe @args
if ($LASTEXITCODE -ne 0) { throw "Blender build failed (exit $LASTEXITCODE)" }

if ($ImportUE) {
    if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) {
        throw "UnrealEditor is running; the commandlet import needs the project unlocked. Close the editor (save first) or run import_weapons.py from it manually."
    }
    . (Join-Path $PSScriptRoot "..\Common\_paths.ps1")
    $importScript = Join-Path $Proj "Scripts\Weapons\import_weapons.py"
    Write-Host "[build_weapons] Importing into UE via $EditorCmdExe ..."
    $PSNativeCommandUseErrorActionPreference = $false
    $scriptArg = if ($Only) { "$importScript --only $Only" } else { $importScript }
    $text = (& $EditorCmdExe $UProject -run=pythonscript "-script=$scriptArg" -AllowCommandletRendering -unattended -nosplash -nop4 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0) { throw "UE import failed (exit $LASTEXITCODE). See Saved/Logs/EbbingRainbow.log." }
    Write-Host $text
    if ($text -notmatch "\[Weapons\] ALL PASS") {
        # commandlet stdout is not guaranteed; fall back to the editor log tail
        $logTail = Get-Content (Join-Path $Proj "Saved\Logs\EbbingRainbow.log") -Tail 400 -ErrorAction SilentlyContinue | Out-String
        if ($logTail -notmatch "\[Weapons\] ALL PASS") {
            throw "UE import did not report PASS (see output above / Saved/Logs)."
        }
        Write-Host "[build_weapons] PASS confirmed via Saved/Logs/EbbingRainbow.log"
    }
    Write-Host "[build_weapons] UE import PASS"
}
Write-Host "[build_weapons] done"
