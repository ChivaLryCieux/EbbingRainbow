# Run the WFC invariant suite and real map checks, without a renderer or screenshots.
param(
    [int[]]$Seeds = @(1, 4, 6, 12, 101),
    [switch]$SkipPlan,
    [ValidateRange(0,4096)][int]$NavSeeds = 0
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\Common\_paths.ps1"

function Invoke-TempleCheck([string]$Name, [string[]]$Options, [string[]]$Required) {
    $log = Join-Path $LogDir "$Name.log"
    $arguments = @("`"$UProject`"") + $Options + @(
        '-nullrhi', '-nosound', '-unattended', '-nop4', '-nosplash',
        '-DisablePython', "-abslog=`"$log`""
    )
    $p = Start-Process -FilePath $EditorExe -ArgumentList $arguments -WindowStyle Hidden -PassThru
    if (-not $p.WaitForExit(180000)) {
        Stop-Process -Id $p.Id -Force
        throw "$Name timed out. See $log"
    }
    if ($p.ExitCode -ne 0) { throw "$Name exited with $($p.ExitCode). See $log" }
    $lines = Get-Content -Encoding UTF8 -LiteralPath $log
    foreach ($pattern in $Required) {
        if (!($lines -match $pattern)) { throw "$Name failed to match $pattern. See $log" }
    }
    if ($lines -match 'Fatal error:|Ensure condition failed|LogER(WFC|Battle): Error:') {
        throw "$Name logged a runtime error. See $log"
    }
    if ($Name -eq 'TempleNav') {
        $lines -match 'Navigation sweep|Navigation rejected'
    } else {
        $lines -match '\[Temple\]|replays:|Route mix|Distinct connection graphs|Court areas |Higher composition score|Arena ready\. Seed=|Test Completed\. Result='
    }
    Write-Output "$Name PASS"
}

if (!$SkipPlan) {
    Invoke-TempleCheck 'TemplePlan' @(
        '-ExecCmds="Automation RunTests EbbingRainbow.WFC.Temple.Plan"',
        '-TestExit="Automation Test Queue Empty"'
    ) @('Test Completed\. Result=\{Success\}.*Temple\.Plan')
}
if ($NavSeeds) {
    Invoke-TempleCheck 'TempleNav' @(
        '"/Game/Battle/Maps/Lvl_ConcreteArena"', '-game', '-ArenaSeed=1', '-ArenaGenerator=3', "-TempleNavSweep=$NavSeeds"
    ) @("\[Temple\] Navigation sweep $NavSeeds/$NavSeeds\b", '\[Temple\] Recast verified .* formations 4/4')
}
foreach ($seed in $Seeds) {
    if ($seed -eq 0) { throw 'Choose a non-zero seed for replay.' }
    Invoke-TempleCheck "Temple_$seed" @(
        '"/Game/Battle/Maps/Lvl_ConcreteArena"', '-game', "-ArenaSeed=$seed", '-TempleCameraSmoke'
    ) @(
        "\[Temple\] Seed=$seed layout=",
        '\[Temple\] Recast verified .* formations 4/4',
        '\[Temple\] Camera PASS labels 8/0/8',
        "Arena ready\. Seed=$seed, attempts=1, player spawns=4, enemy spawns=4",
        'LogERBattle: \[Battle\] === .* 1 .* 8 '
    )
}
