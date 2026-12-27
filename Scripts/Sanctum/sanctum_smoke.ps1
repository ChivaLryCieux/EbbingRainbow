param(
    [int]$Seed = 1,
    [ValidateRange(1,100)][int]$Samples = 1,
    [switch]$InputTest,
    [switch]$DroneTest,
    [switch]$WeaponTest,
    [switch]$RenderVFX,
    [switch]$InventoryTest
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\Common\_paths.ps1"
if ($Seed -eq 0) { throw 'Use a nonzero seed' }
if ((@($InputTest.IsPresent, $DroneTest.IsPresent, $WeaponTest.IsPresent, $InventoryTest.IsPresent) -eq $true).Count -gt 1) { throw 'Choose one test per run' }
$mode = if ($DroneTest) { 'SanctumDroneSmoke' } elseif ($InputTest) { 'SanctumInputSmoke' } elseif ($WeaponTest) { 'WeaponSmoke' } elseif ($InventoryTest) { 'InventorySmoke' } else { 'SanctumSmoke' }
$log = Join-Path $LogDir "${mode}_$Seed.log"
$procArgs = @(
    "`"$UProject`"", '"/Game/Battle/Maps/Lvl_Sanctum"', '-game', '-unattended',
    '-nullrhi', '-nosound', '-nop4', '-nosplash', '-DisablePython', "-$mode", '-UseFixedTimeStep', '-FPS=60',
    "-SanctumSeed=$Seed", "-SanctumSamples=$Samples", "-abslog=`"$log`""
)
if ($DroneTest) {
    $procArgs += @('-AgentMode', '-NoDeployScreen', '-ExitTimeout=210')
}
if ($RenderVFX) {
    if (!$WeaponTest -and !$InputTest) { throw 'Use -RenderVFX with -WeaponTest or -InputTest' }
    $log = Join-Path $LogDir "${mode}_${Seed}_VFX.log"
    $procArgs = @($procArgs | Where-Object { $_ -ne '-nullrhi' -and $_ -notlike '-abslog=*' })
    $procArgs += @('-RenderOffscreen', '-RenderVFX', '-ResX=960', '-ResY=540', "-abslog=`"$log`"")
}
$p = Start-Process -FilePath $EditorExe -ArgumentList $procArgs -WindowStyle Hidden -PassThru
if (!$p.WaitForExit(240000)) {
    Stop-Process -Id $p.Id -Force
    throw "Timed out. See $log"
}
$lines = Get-Content -Encoding UTF8 -LiteralPath $log
$lines -match '\[Sanctum\]|\[Weapon\]|\[Inventory\]'
$ok = if ($DroneTest) {
    $lines -match '\[Sanctum\] Drone PASS'
} elseif ($WeaponTest) {
    ($lines -match '\[Weapon\] Smoke PASS') -and ($lines -match '\[Weapon\] Niagara assets PASS') -and
        (!$RenderVFX -or (($lines -match '\[Weapon\] Niagara activation PASS') -and
                          ($lines -match '\[Weapon\] plume velocity PASS')))
} elseif ($InventoryTest) {
    $lines -match '\[Inventory\] Smoke PASS'
} elseif ($InputTest) {
    $lines -match '\[Sanctum\] Input PASS'
} else {
    ($lines -match '\[Sanctum\] plans 10000 PASS') -and ($lines -match "\[Sanctum\] PASS .*real floors=$Samples ")
}
if ($p.ExitCode -ne 0 -or !$ok -or
    ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:|LogNiagara: Error:')) {
    throw "Sanctum smoke failed. See $log"
}
