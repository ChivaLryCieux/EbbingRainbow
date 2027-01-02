param(
    [ValidateRange(15, 144)][int]$Fps = 60,
    [switch]$ScaleTest,
    [switch]$CalderaWalk,
    [switch]$CalderaFractureTest,
    [switch]$GlacierTest,
    [switch]$GravityTest,
    [switch]$Profile,
    [switch]$TrailStart,
    [switch]$HallOffsetTest,
    [switch]$FrontEndTest,
    [switch]$ReliquaryOnly,
    [switch]$OasisGameplayTest,
    [switch]$SatelliteTest,
    [switch]$RenderVFX
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\Common\_paths.ps1"
$name = if ($ScaleTest) { "OrbitalScale_$Fps" } elseif ($Profile -or $Fps -ne 60) { "OrbitalSmoke_$Fps" } else { "OrbitalSmoke" }
$map = '/Game/Battle/Maps/Lvl_Cosmos'
if ($FrontEndTest) {
    if ($CalderaWalk -or $GlacierTest -or $GravityTest -or $ScaleTest -or $Profile -or $TrailStart -or $HallOffsetTest) { throw 'Use -FrontEndTest as a separate run.' }
    $name = 'OrbitalFrontEnd'
}
if ($TrailStart) {
    $map += '?HallBase=0'
    $name += '_Trail'
}
$extra = @()
if ($RenderVFX -and !$OasisGameplayTest -and !$SatelliteTest) { throw 'Use -RenderVFX with -OasisGameplayTest or -SatelliteTest.' }
$renderArgs = @('-nullrhi')
if ($CalderaWalk) {
    if ($CalderaFractureTest -or $GlacierTest -or $GravityTest -or $ScaleTest -or $Profile -or $TrailStart -or $HallOffsetTest) { throw 'Use -CalderaWalk as a separate run.' }
    $name = "CalderaWalk_$Fps"
    $extra += '-CalderaWalk'
}
if ($CalderaFractureTest) {
    if ($CalderaWalk -or $GlacierTest -or $GravityTest -or $ScaleTest -or $Profile -or $TrailStart -or $HallOffsetTest -or $FrontEndTest -or $ReliquaryOnly -or $OasisGameplayTest) { throw 'Use -CalderaFractureTest as a separate run.' }
    $name = "CalderaFractureTest_$Fps"
    $extra += '-CalderaFractureTest'
}
if ($GlacierTest) {
    if ($CalderaWalk -or $GravityTest -or $ScaleTest -or $Profile -or $TrailStart -or $HallOffsetTest) { throw 'Use -GlacierTest as a separate run.' }
    $name = "GlacierTest_$Fps"
    $extra += '-GlacierTest'
}
if ($GravityTest) {
    if ($CalderaWalk -or $GlacierTest -or $ScaleTest -or $Profile -or $TrailStart -or $HallOffsetTest -or $ReliquaryOnly) { throw 'Use -GravityTest as a separate run.' }
    $name = "GravityTest_$Fps"
    $extra += '-GravityTest'
}
if ($ReliquaryOnly) {
    if ($CalderaWalk -or $GlacierTest -or $GravityTest -or $ScaleTest -or $Profile -or $TrailStart -or $HallOffsetTest -or $FrontEndTest -or $OasisGameplayTest) { throw 'Use -ReliquaryOnly as a separate run.' }
    $name = "ReliquaryOnly_$Fps"
    $extra += '-ReliquaryOnly'
}
if ($SatelliteTest) {
    if ($CalderaWalk -or $CalderaFractureTest -or $GlacierTest -or $GravityTest -or $ScaleTest -or $Profile -or $TrailStart -or $HallOffsetTest -or $FrontEndTest -or $ReliquaryOnly -or $OasisGameplayTest) { throw 'Use -SatelliteTest as a separate run.' }
    $name = "SatelliteTest_$Fps"
    $extra += '-SatelliteTest'
}
if ($OasisGameplayTest) {
    if ($CalderaWalk -or $GlacierTest -or $GravityTest -or $ScaleTest -or $Profile -or $TrailStart -or $HallOffsetTest -or $FrontEndTest -or $ReliquaryOnly) { throw 'Use -OasisGameplayTest as a separate run.' }
    $name = "OasisGameplayTest_$Fps"
    $extra += '-OasisGameplayTest'
}
if ($SatelliteTest -or $OasisGameplayTest) {
    if ($RenderVFX) {
        $name += '_Render'
        $renderArgs = @('-RenderOffscreen', '-RenderVFX', '-ResX=960', '-ResY=540')
    }
}
if ($HallOffsetTest) {
    $name += '_HallOffset'
    $extra += '-HallOffsetTest'
}
$log = Join-Path $LogDir "$name.log"
if ($ScaleTest) { $extra += '-OrbitalScaleTest' }
if ($Profile) { $extra += "-csvCaptureFrames=$($Fps * 18)" }
if ($ScaleTest -or $Profile) { $extra += @('-AgentMode', '-AgentSeed=1', '-SanctumSeed=1') }
$smokeFlag = if ($FrontEndTest) { '-OrbitalFrontEndSmoke' } else { '-OrbitalSmoke' }
$p = Start-Process -FilePath $EditorExe -ArgumentList (@(
    "`"$UProject`"", $map, '-game', '-unattended',
    '-nosound', '-nop4', '-nosplash', '-DisablePython', $smokeFlag,
    '-UseFixedTimeStep', "-FPS=$Fps", "-abslog=`"$log`""
) + $renderArgs + $extra) -WindowStyle Hidden -PassThru
if (!$p.WaitForExit(180000)) {
    Stop-Process -Id $p.Id -Force
    throw "Orbital smoke timed out. See $log"
}
$lines = Get-Content -Encoding UTF8 -LiteralPath $log
$lines -match '\[Orbital\]'
if ($SatelliteTest) {
    if ($p.ExitCode -ne 0 -or !($lines -match '\[Orbital\] Satellite PASS') -or
        !($lines -match '\[Orbital\] Satellite interior PASS') -or
        !($lines -match '\[Orbital\] Satellite floors PASS') -or
        ($RenderVFX -and !($lines -match '\[Orbital\] Satellite Niagara PASS')) -or
        ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:')) {
        throw "Satellite test failed. See $log"
    }
    return
}
if ($FrontEndTest) {
    if ($p.ExitCode -ne 0 -or !($lines -match 'Cosmos start \+ Esc pause Hall front-end PASS') -or
        ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:')) {
        throw "Orbital front-end test failed. See $log"
    }
    return
}
if ($CalderaFractureTest) {
    if ($p.ExitCode -ne 0 -or !($lines -match '\[Orbital\] Caldera intact PASS') -or
        !($lines -match '\[Orbital\] Caldera intact & bomb PASS') -or
        !($lines -match '\[Orbital\] Caldera 4-layer shatter PASS') -or
        !($lines -match '\[Orbital\] Caldera fracture test PASS') -or
        ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:')) {
        throw "Caldera fracture test failed. See $log"
    }
    return
}
if ($CalderaWalk) {
    if ($p.ExitCode -ne 0 -or !($lines -match '\[Orbital\] Caldera walk PASS') -or
        !($lines -match '\[Orbital\] Caldera A3 shift 2-cycle carry, jump, bridge & detour PASS') -or
        ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:')) {
        throw "Caldera walk failed. See $log"
    }
    return
}
if ($GlacierTest) {
    if ($p.ExitCode -ne 0 -or !($lines -match '\[Orbital\] Glacier flight & tide PASS') -or
        !($lines -match '\[Orbital\] Glacier ocean PASS') -or
        !($lines -match '\[Orbital\] Glacier grove PASS') -or
        !($lines -match '\[Orbital\] Glacier ring PASS') -or
        !($lines -match '\[Orbital\] Glacier ring walk PASS side=1 ') -or
        !($lines -match '\[Orbital\] Glacier ring walk PASS side=-1 ') -or
        ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:')) {
        throw "Glacier test failed. See $log"
    }
    return
}
if ($GravityTest) {
    if ($p.ExitCode -ne 0 -or !($lines -match '\[Orbital\] Gravity capture & Skiff physics PASS') -or
        ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:')) {
        throw "Gravity test failed. See $log"
    }
    return
}
if ($OasisGameplayTest) {
    if ($p.ExitCode -ne 0 -or !($lines -match '\[Orbital\] Oasis gameplay PASS') -or
        !($lines -match '\[Orbital\] Greenway links PASS') -or
        !($lines -match '\[Orbital\] Oasis zipline PASS') -or
        ($RenderVFX -and !($lines -match '\[Orbital\] Zipline Niagara PASS')) -or
        ($RenderVFX -and !($lines -match '\[Orbital\] Orbit sparks PASS')) -or
        ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:')) {
        throw "Oasis gameplay test failed. See $log"
    }
    return
}
$ok = ($lines -match '\[Orbital\] Smoke PASS')
if ($ReliquaryOnly) {
    if (!($lines -match '\[Orbital\] Reliquary 6-face gravity PASS') -or
        !($lines -match '\[Orbital\] Reliquary Spider Boss PASS') -or
        !($lines -match '\[Orbital\] Reliquary ring trench & sealed exit PASS') -or
        !($lines -match '\[Orbital\] Reliquary exit PASS') -or
        !($lines -match '\[Orbital\] Reliquary combat PASS') -or
        !($lines -match '\[Orbital\] Reliquary revisit PASS')) {
        throw "Reliquary smoke checks did not all pass. See $log"
    }
    if ($p.ExitCode -ne 0 -or !$ok -or
        ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:')) {
        throw "Reliquary smoke failed. See $log"
    }
    return
}
if (!($lines -match 'Oasis Hall two-way walk PASS')) { throw "Hall walk was not verified. See $log" }
if ($HallOffsetTest -and !($lines -match 'Hall offset applied in play world')) { throw "Hall offset test did not run. See $log" }
if ($TrailStart -and !($lines -match 'Hall shell and trail spawn PASS')) { throw "Trail spawn failed. See $log" }
if ($ScaleTest -and !($lines -match '\[Orbital\] DetailGrid PASS')) { throw "Orbital scale test did not run. See $log" }
if ($p.ExitCode -ne 0 -or !$ok -or
    ($lines -match 'Fatal error:|Ensure condition failed|LogERWFC: Error:|LogWindows: Error:')) {
    throw "Orbital smoke failed. See $log"
}
