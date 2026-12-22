param(
    [int]$Seed = 1,
    [switch]$NatureOnly
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\Common\_paths.ps1"
if (!$Seed) { throw 'Use a nonzero seed' }
if (!$NatureOnly) {
    throw 'The old three-level campaign smoke is retired: Lvl_Sanctum is now the standalone Reliquary test map. Use sanctum_smoke.ps1 and orbital_smoke.ps1 for current validation.'
}
$map = if ($NatureOnly) { 'Lvl_Woodland' } else { 'Lvl_Sanctum' }
$log = Join-Path $LogDir "CampaignSmoke_${map}_$Seed.log"
$arguments = @(
    "`"$UProject`"", "/Game/Battle/Maps/$map", '-game', '-AgentMode', '-nullrhi', '-nosound',
    '-nop4', '-DisablePython', '-CampaignSmoke', '-UseFixedTimeStep',
    '-FPS=60', "-SanctumSeed=$Seed", '-ExitTimeout=1200', "-abslog=`"$log`""
)
# The direct valley run also exercises live enemy fire.
if (!$NatureOnly) { $arguments += '-SanctumInputSmoke' }
$p = Start-Process -FilePath $EditorExe -ArgumentList $arguments -WindowStyle Hidden -PassThru
if (!$p.WaitForExit(1230000)) {
    Stop-Process -Id $p.Id -Force
    throw "Campaign timed out. See $log"
}
$lines = Get-Content -Encoding UTF8 -LiteralPath $log
$lines -match '\[(Sanctum|Nature|Orbital|Campaign)\]'
$power = if ($NatureOnly) { 0 } else { 1 }
if ($p.ExitCode -ne 0 -or
    (!$NatureOnly -and !($lines -match '\[Sanctum\] Input PASS')) -or
    !($lines -match '\[Nature\] PASS kills=8 rewards=2') -or
    !($lines -match "\[Orbital\] Campaign power=$power haste=2") -or
    !($lines -match '\[Orbital\] Campaign complete cores=9') -or
    !($lines -match '\[Campaign\] PASS returned to hall') -or
    ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:')) {
    throw "Campaign smoke failed. See $log"
}
