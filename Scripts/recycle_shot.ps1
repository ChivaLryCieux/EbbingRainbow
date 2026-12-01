# 启动 -game 进 Lvl_Recycle, 用 -RecycleSmoke 自动指挥无人机, 分阶段整屏截图后关进程。
param(
    [int]$FirstWaitSec = 18,
    [int]$SecondWaitSec = 13,
    [int]$ResX = 1920,
    [int]$ResY = 1080,
    [string[]]$ExtraArgs = @()
)
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -TypeDefinition 'using System.Runtime.InteropServices; public static class RecycleDpi { [DllImport("user32.dll")] public static extern bool SetProcessDPIAware(); }'
[RecycleDpi]::SetProcessDPIAware() | Out-Null
$outDir = "D:\EbbingRainbow\Saved\Screenshots"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$args = @("D:\EbbingRainbow\EbbingRainbow.uproject", "/Game/Battle/Maps/Lvl_Recycle",
    "-game", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-ForceRes", "-WinX=0", "-WinY=0", "-RecycleSmoke", "-log") + $ExtraArgs
$p = Start-Process "D:\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList $args -PassThru
function Capture($path) {
    $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
}
Start-Sleep $FirstWaitSec
$one = Join-Path $outDir "RecycleMissionA.png"
Capture $one
Start-Sleep $SecondWaitSec
$two = Join-Path $outDir "RecycleMissionB.png"
Capture $two
Start-Sleep 3
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
Write-Output $one
Write-Output $two
