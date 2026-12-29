param(
    [int]$Fps = 60,
    [switch]$RenderVFX
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\Common\_paths.ps1"
$log = Join-Path $LogDir 'ArenaSmoke.log'
if ($RenderVFX) { $log = Join-Path $LogDir 'ArenaSmokeRender.log' }
$procArgs = @(
    "`"$UProject`"", '"/Game/Battle/Maps/Lvl_Arena"', '-game', '-unattended',
    '-nosound', '-nop4', '-nosplash', '-DisablePython',
    '-ArenaSmoke', '-UseFixedTimeStep', "-FPS=$Fps", "-abslog=`"$log`""
)
if ($RenderVFX) {
    $procArgs += @('-RenderOffscreen', '-RenderVFX', '-ResX=960', '-ResY=540')
} else {
    $procArgs += '-nullrhi'
}
$p = Start-Process -FilePath $EditorExe -ArgumentList $procArgs -WindowStyle Hidden -PassThru
if (!$p.WaitForExit(300000)) {
    Stop-Process -Id $p.Id -Force
    throw "Arena smoke timed out. See $log"
}
$lines = Get-Content -Encoding UTF8 -LiteralPath $log
$lines -match '\[Arena\]'
$ok = ($lines -match '\[Arena\] Smoke PASS ') -and ($lines -match '\[Arena\] Prism PASS ')
if ($RenderVFX) {
    $ok = $ok -and ($lines -match 'Prism PASS .*rendered=1') -and ($lines -match 'Prism volley PASS') -and
        !($lines -match 'Failed to compile Material|LogNiagara: Error:|LogShaderCompilers: Error:')
}
if ($p.ExitCode -ne 0 -or !$ok -or
    ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:')) {
    throw "Arena smoke failed (exit=$($p.ExitCode)). See $log"
}
