param(
    [int]$Seed = 1,
    [ValidateRange(1,100)][int]$Samples = 1,
    [switch]$InputTest,
    [switch]$DroneTest
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\Common\_paths.ps1"
if ($Seed -eq 0) { throw 'Use a nonzero seed' }
if ($InputTest -and $DroneTest) { throw 'Choose one test per run' }
$mode = if ($DroneTest) { 'SanctumDroneSmoke' } elseif ($InputTest) { 'SanctumInputSmoke' } else { 'SanctumSmoke' }
$log = Join-Path $LogDir "${mode}_$Seed.log"
$procArgs = @(
    "`"$UProject`"", '"/Game/Battle/Maps/Lvl_Sanctum"', '-game', '-unattended',
    '-nullrhi', '-nosound', '-nop4', '-nosplash', '-DisablePython', "-$mode", '-UseFixedTimeStep', '-FPS=60',
    "-SanctumSeed=$Seed", "-SanctumSamples=$Samples", "-abslog=`"$log`""
)
if ($DroneTest) {
    $procArgs += @('-AgentMode', '-NoDeployScreen', '-ExitTimeout=210')
}
$p = Start-Process -FilePath $EditorExe -ArgumentList $procArgs -WindowStyle Hidden -PassThru
if (!$p.WaitForExit(240000)) {
    Stop-Process -Id $p.Id -Force
    throw "Timed out. See $log"
}
$lines = Get-Content -Encoding UTF8 -LiteralPath $log
$lines -match '\[Sanctum\]'
$ok = if ($DroneTest) {
    $lines -match '\[Sanctum\] Drone PASS'
} elseif ($InputTest) {
    $lines -match '\[Sanctum\] Input PASS'
} else {
    ($lines -match '\[Sanctum\] plans 10000 PASS') -and ($lines -match "\[Sanctum\] PASS .*real floors=$Samples ")
}
if ($p.ExitCode -ne 0 -or !$ok -or
    ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:')) {
    throw "Sanctum smoke failed. See $log"
}
