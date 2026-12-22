param(
    [int]$Fps = 60
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\Common\_paths.ps1"
$log = Join-Path $LogDir 'ArenaSmoke.log'
$procArgs = @(
    "`"$UProject`"", '"/Game/Battle/Maps/Lvl_Arena"', '-game', '-unattended',
    '-nullrhi', '-nosound', '-nop4', '-nosplash', '-DisablePython',
    '-ArenaSmoke', '-UseFixedTimeStep', "-FPS=$Fps", "-abslog=`"$log`""
)
$p = Start-Process -FilePath $EditorExe -ArgumentList $procArgs -WindowStyle Hidden -PassThru
if (!$p.WaitForExit(300000)) {
    Stop-Process -Id $p.Id -Force
    throw "Arena smoke timed out. See $log"
}
$lines = Get-Content -Encoding UTF8 -LiteralPath $log
$lines -match '\[Arena\]'
$ok = [bool]($lines -match '\[Arena\] Smoke PASS ')
if ($p.ExitCode -ne 0 -or !$ok -or
    ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:')) {
    throw "Arena smoke failed (exit=$($p.ExitCode)). See $log"
}
