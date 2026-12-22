$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\Common\_paths.ps1"
$log = Join-Path $LogDir "OrbitalView.log"
$p = Start-Process -FilePath $EditorExe -ArgumentList @(
    "`"$UProject`"", '/Game/Battle/Maps/Lvl_Cosmos', '-game', '-AgentMode',
    '-nullrhi', '-nosound', '-nop4', '-DisablePython', '-ViewSmoke',
    '-UseFixedTimeStep', '-FPS=60', '-ExitTimeout=150', "-abslog=`"$log`""
) -WindowStyle Hidden -PassThru
if (!$p.WaitForExit(180000)) {
    Stop-Process -Id $p.Id -Force
    throw "View smoke timed out. See $log"
}
$lines = Get-Content -Encoding UTF8 -LiteralPath $log
$lines -match '\[View\]'
if ($p.ExitCode -ne 0 -or !($lines -match '\[View\] PASS') -or
    ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:')) {
    throw "View smoke failed. See $log"
}
