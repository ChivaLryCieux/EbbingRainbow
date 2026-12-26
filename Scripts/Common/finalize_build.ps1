# Scripts/Common/finalize_build.ps1 —— 收尾：查脏资产 → 退出编辑器 → 全量构建 → (可选)烟测 → 重开编辑器。
#
# 用法（工程根目录）：
#   powershell -ExecutionPolicy Bypass -File Scripts/Common/finalize_build.ps1
#   ... -Smoke Plans,Input,Nature,Orbital     # 构建通过后跑对应无头烟测
#   ... -NoReopen                                       # 完成后不重开编辑器
#
# 退出码：
#   0 成功    1 构建失败    2 有未保存资产（编辑器未关闭）    3 编辑器开着但 MCP 不通，无法确认脏资产（编辑器未关闭）
#   4 编辑器未能在超时内退出（未强杀）    5 烟测未通过
# 构建失败 / 烟测未过时仍会重开编辑器（除非 -NoReopen），避免留下一个关着的编辑器。
# 本脚本从不强杀编辑器，也不丢弃未保存内容。

param(
    [ValidateSet('Plans', 'Input', 'Nature', 'Orbital', 'Weapon')]
    [string[]]$Smoke = @(),
    [switch]$NoReopen,
    [int]$ExitTimeoutSec = 180
)
$ErrorActionPreference = 'Continue'
. "$PSScriptRoot\_paths.ps1"
Set-Location $Proj
$null = New-Item -ItemType Directory -Force -Path $LogDir
$BuildLog = Join-Path $LogDir 'finalize_build.log'

function Get-ProjectEditors {
    # 只匹配打开本工程的 UnrealEditor.exe，避免误伤其他实例
    Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe'" |
        Where-Object { $_.CommandLine -and ($_.CommandLine -replace '/', '\') -like "*$UProject*" }
}

function Wait-NoProcess([scriptblock]$Query, [int]$TimeoutSec) {
    $deadline = (Get-Date).AddSeconds($TimeoutSec)
    while ((Get-Date) -lt $deadline) {
        if (-not (& $Query)) { return $true }
        Start-Sleep -Seconds 1
    }
    return [bool](-not (& $Query))
}

function Open-Editor {
    if ($NoReopen) { Write-Host '[finalize] -NoReopen：不重开编辑器'; return }
    if (-not $script:EditorWasOpen) { Write-Host '[finalize] 启动前编辑器未打开，不重开'; return }
    Write-Host '[finalize] 重新打开编辑器'
    Start-Process -FilePath $EditorExe -ArgumentList "`"$UProject`""
}

$script:EditorWasOpen = $false
$editors = @(Get-ProjectEditors)

# ---- 1) 脏资产检查 + 退出编辑器 ----
if ($editors.Count -gt 0) {
    $script:EditorWasOpen = $true
    Write-Host "[finalize] 检测到编辑器 PID=$($editors.ProcessId -join ',')，检查脏资产…"
    $py = "import unreal,json; d=lambda f:[str(p) for p in f()]; print('DIRTYJSON '+json.dumps({'content':d(unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages),'map':d(unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages)}))"
    $out = (& python -m steeragents exec-py $py 2>&1 | Out-String)
    $m = [regex]::Match($out, 'DIRTYJSON (\{.*\})')
    if (-not $m.Success) {
        Write-Host '[finalize] 无法通过 MCP 读取脏资产状态，已中止，编辑器保持打开。输出：'
        Write-Host $out
        exit 3
    }
    $dirty = $m.Groups[1].Value | ConvertFrom-Json
    $items = @($dirty.content) + @($dirty.map) | Where-Object { $_ }
    if ($items.Count -gt 0) {
        Write-Host "[finalize] 有 $($items.Count) 个未保存资产 / 关卡，已中止，编辑器保持打开。请保存后重试："
        $items | ForEach-Object { Write-Host "  - $_" }
        exit 2
    }
    Write-Host '[finalize] 无脏资产，请求编辑器正常退出…'
    & python -m steeragents call EditorToolset.EditorAppToolset ExitEditor 2>&1 | Out-Host
    $gone = Wait-NoProcess { Get-ProjectEditors } $ExitTimeoutSec
    if (-not $gone) {
        Write-Host "[finalize] 编辑器 $ExitTimeoutSec 秒内未退出（可能弹出了对话框），未强杀，已中止。"
        exit 4
    }
    # LiveCodingConsole 随编辑器退出；稍等以免占用 UBT 互斥
    $null = Wait-NoProcess { Get-Process LiveCodingConsole -ErrorAction SilentlyContinue } 30
    Write-Host '[finalize] 编辑器已退出'
} else {
    Write-Host '[finalize] 编辑器未运行，直接构建'
}

# ---- 1.5) 单向 include 边界检查 ----
Write-Host '[finalize] 检查单向 #include 边界…'
& python "$PSScriptRoot\check_include_boundaries.py"
if ($LASTEXITCODE -ne 0) {
    Write-Host '[finalize] include 边界检查未通过，已中止构建。'
    Open-Editor
    exit 1
}

# ---- 2) 全量构建 ----
Write-Host '[finalize] 全量构建 EbbingRainbowEditor Win64 Development …'
& $BuildBat EbbingRainbowEditor Win64 Development "-Project=$UProject" -WaitMutex 2>&1 | Tee-Object -FilePath $BuildLog | Select-Object -Last 25 | Out-Host
$buildCode = $LASTEXITCODE
if ($buildCode -ne 0) {
    Write-Host "[finalize] 构建失败（退出码 $buildCode），完整日志：$BuildLog"
    Open-Editor
    exit 1
}
Write-Host '[finalize] 构建 PASS'

# ---- 3) 烟测（可选） ----
$smokeMap = @{
    Plans    = { & "$Proj\Scripts\Sanctum\sanctum_smoke.ps1" -Seed 1 -Samples 100 }
    Input    = { & "$Proj\Scripts\Sanctum\sanctum_smoke.ps1" -Seed 1 -InputTest }
    Nature   = { & "$Proj\Scripts\Sanctum\campaign_smoke.ps1" -Seed 8 -NatureOnly }
    Orbital  = { & "$Proj\Scripts\Orbital\orbital_smoke.ps1" }
    Weapon   = { & "$Proj\Scripts\Sanctum\sanctum_smoke.ps1" -Seed 1 -WeaponTest }
}
$smokeFailed = @()
foreach ($name in $Smoke) {
    Write-Host "[finalize] 烟测 $name …"
    $lines = @(& $smokeMap[$name] 2>&1 | ForEach-Object { "$_" })
    $lines | Select-String -Pattern 'PASS|FAIL|ERROR' | ForEach-Object { Write-Host "  $($_.Line)" }
    # 不只看退出码：必须有 PASS 输出且无 FAIL
    $hasPass = [bool]($lines | Select-String -Pattern 'PASS' -Quiet)
    $hasFail = [bool]($lines | Select-String -Pattern '\bFAIL' -Quiet)
    if (-not $hasPass -or $hasFail) { $smokeFailed += $name }
}
if ($smokeFailed.Count -gt 0) {
    Write-Host "[finalize] 烟测未通过：$($smokeFailed -join ', ')（日志见 Saved/Logs）"
    Open-Editor
    exit 5
}

Open-Editor
Write-Host '[finalize] 完成'
exit 0
