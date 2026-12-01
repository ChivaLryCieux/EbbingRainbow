# Launch Lvl_Hall with -HallLoopSmoke and capture the three loop moments from the smoke log.
param(
    [double]$FirstMomentDelaySec = 2.2,
    [double]$SecondMomentDelaySec = 0.35,
    [double]$ThirdMomentDelaySec = 0.7,
    [int]$ResX = 1920,
    [int]$ResY = 1080
)
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -TypeDefinition 'using System.Runtime.InteropServices; public static class HallLoopDpi { [DllImport("user32.dll")] public static extern bool SetProcessDPIAware(); }'
[HallLoopDpi]::SetProcessDPIAware() | Out-Null
$outDir = "D:\EbbingRainbow\Saved\Screenshots"
$logPath = "D:\EbbingRainbow\Saved\Logs\EbbingRainbow.log"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
if (Test-Path $logPath) { Remove-Item $logPath -Force }
$args = @("D:\EbbingRainbow\EbbingRainbow.uproject", "/Game/Battle/Maps/Lvl_Hall",
    "-game", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-ForceRes", "-WinX=0", "-WinY=0", "-unattended", "-HallLoopSmoke", "-log")
$p = Start-Process "D:\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList $args -PassThru
function Capture($path) {
    $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
}
function Test-LogPattern($pattern) {
    if (-not (Test-Path $logPath)) { return $false }
    $content = Get-Content $logPath -Raw -ErrorAction SilentlyContinue
    return ($null -ne $content -and $content.Contains($pattern))
}
function Wait-LogPattern($pattern, [double]$timeoutSec) {
    $start = Get-Date
    while (((Get-Date) - $start).TotalSeconds -lt $timeoutSec) {
        if (Test-LogPattern $pattern) { return $true }
        if ($p.HasExited) { return $false }
        Start-Sleep -Milliseconds 120
    }
    return $false
}
$one = Join-Path $outDir "HallLoopA.png"
$two = Join-Path $outDir "HallLoopB.png"
$three = Join-Path $outDir "HallLoopC.png"
if (Wait-LogPattern "[HallLoopSmoke] entered first person" 45) {
    Start-Sleep $FirstMomentDelaySec
    Capture $one
}
if (Wait-LogPattern "[HallLoopSmoke] grabbed power candidate" 30) {
    Start-Sleep $SecondMomentDelaySec
    Capture $two
}
if (Wait-LogPattern "[HallLoopSmoke] insert power" 20) {
    Start-Sleep $ThirdMomentDelaySec
    Capture $three
}
Wait-LogPattern "[HallLoopSmoke] done" 20 | Out-Null
Start-Sleep 1
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
Write-Output $one
Write-Output $two
Write-Output $three
