# Scripts/Common/setup_machine.ps1 —— 跨设备 Clone 后的环境体检与一键交接脚本（幂等）。
# 用法：
#   仅检查现状：
#     powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1
#   自动写入本机环境变量 / 修复 junction / 注册 EditorSettings.ini / 安装 steeragents 客户端：
#     powershell -ExecutionPolicy Bypass -File Scripts/Common/setup_machine.ps1 -Apply -InstallPythonClient
param(
    [switch]$Apply,
    [switch]$InstallPythonClient,
    [string]$UERoot = "",
    [string]$SteerAgentsPath = ""
)

$ErrorActionPreference = "Stop"

if ($UERoot) { $env:UE_ROOT = $UERoot }
if ($SteerAgentsPath) { $env:STEERAGENTS_HOME = $SteerAgentsPath }

. "$PSScriptRoot\_paths.ps1"

function Write-Check([string]$Status, [string]$Label, [string]$Detail) {
    $color = switch ($Status) {
        "OK"   { "Green" }
        "WARN" { "Yellow" }
        "MISS" { "Red" }
        default { "Cyan" }
    }
    Write-Host ("[{0,-4}] {1,-26} {2}" -f $Status, $Label, $Detail) -ForegroundColor $color
}

Write-Host "=== EbbingRainbow 跨机交接环境检查 ===" -ForegroundColor Cyan
Write-Host "Project Root : $Proj"
Write-Host "UE 5.8 Root  : $UE"

# 1. uproject EngineAssociation
$uprojObj = Get-Content -Raw -Encoding UTF8 $UProject | ConvertFrom-Json
$assoc = $uprojObj.EngineAssociation
Write-Check "OK" "EngineAssociation" $assoc

# 2. User Env Vars
$envVars = @("UE_ROOT", "STEERAGENTS_HOME", "STEER_EDITOR_CMD", "STEER_BUILD_BAT", "GIT_CLONE_PROTECTION_ACTIVE")
$desiredEnv = @{
    "UE_ROOT"          = $UE
    "STEER_EDITOR_CMD" = $EditorExe
    "STEER_BUILD_BAT"  = $BuildBat
}
if ($SteerAgentsHome) {
    $desiredEnv["STEERAGENTS_HOME"] = $SteerAgentsHome
}

if ($Apply) {
    foreach ($kv in $desiredEnv.GetEnumerator()) {
        $cur = [Environment]::GetEnvironmentVariable($kv.Key, "User")
        if ($cur -ne $kv.Value) {
            [Environment]::SetEnvironmentVariable($kv.Key, $kv.Value, "User")
            Write-Check "FIX" "User Env $($kv.Key)" "set -> $($kv.Value)"
        }
        [Environment]::SetEnvironmentVariable($kv.Key, $kv.Value, "Process")
    }
}

foreach ($name in $envVars) {
    $uVal = [Environment]::GetEnvironmentVariable($name, "User")
    if ($uVal) {
        Write-Check "OK" "Env:$name" $uVal
    } else {
        $hint = if ($desiredEnv.ContainsKey($name)) { "(可加 -Apply 自动写入: $($desiredEnv[$name]))" } else { "(未设置)" }
        Write-Check "WARN" "Env:$name" $hint
    }
}

# 3. SteerAgents junction
$junctionPath = Join-Path $Proj "Plugins\SteerAgents"
$junctionOk = $false
if (Test-Path $junctionPath) {
    $item = Get-Item $junctionPath -Force
    $targetPlugin = Join-Path $junctionPath "SteerAgents.uplugin"
    if (Test-Path $targetPlugin) {
        $junctionOk = $true
        $targetStr = if ($item.Target) { ($item.Target -join ", ") } else { "local directory" }
        Write-Check "OK" "Plugins/SteerAgents" "-> $targetStr"
    }
}
if (-not $junctionOk) {
    if ($Apply -and $SteerAgentsHome) {
        if (Test-Path $junctionPath) { cmd /c rmdir "`"$junctionPath`"" | Out-Null }
        cmd /c mklink /J "`"$junctionPath`"" "`"$SteerAgentsHome`"" | Out-Null
        if (Test-Path (Join-Path $junctionPath "SteerAgents.uplugin")) {
            Write-Check "FIX" "Plugins/SteerAgents" "created junction -> $SteerAgentsHome"
        } else {
            Write-Check "MISS" "Plugins/SteerAgents" "junction creation failed"
        }
    } else {
        $msg = if ($SteerAgentsHome) { "缺失或无效 (可用 -Apply 联接到 $SteerAgentsHome)" } else { "缺失且未找到 SteerAgents 仓库 (设置 -SteerAgentsPath 或 STEERAGENTS_HOME)" }
        Write-Check "WARN" "Plugins/SteerAgents" $msg
    }
}

# 4. Compiled Binaries
$binChecks = @(
    @{ Label = "Game DLL";        Path = (Join-Path $Proj "Binaries\Win64\UnrealEditor-EbbingRainbow.dll") },
    @{ Label = "SpinePlugin DLL"; Path = (Join-Path $Proj "Plugins\SpinePlugin\Binaries\Win64\UnrealEditor-SpinePlugin.dll") },
    @{ Label = "SteerAgents DLL"; Path = (Join-Path $Proj "Plugins\SteerAgents\Binaries\Win64\UnrealEditor-SteerAgents.dll") }
)
foreach ($b in $binChecks) {
    if (Test-Path $b.Path) {
        Write-Check "OK" $b.Label "ready"
    } else {
        Write-Check "WARN" $b.Label "missing (需运行 Build.bat 编译 C++)"
    }
}

# 5. Fab 8K Textures
$fabDir = Join-Path $Proj "Content\Fab\Sci-fi_Interior_20"
$fabCount = if (Test-Path $fabDir) { (Get-ChildItem $fabDir -Filter "*_BaseColor.uasset" -ErrorAction SilentlyContinue | Measure-Object).Count } else { 0 }
if ($fabCount -ge 10) {
    Write-Check "OK" "Fab 8K Textures" "$fabCount BaseColor textures present"
} else {
    Write-Check "WARN" "Fab 8K Textures" "仅找到 $fabCount 张贴图（可从 Fab 下载 Sci-fi Interior 20 补齐）"
}

# 6. EditorSettings.ini CreatedProjectPaths
$parentDirFwd = (Split-Path -Parent $Proj) -replace '\\', '/'
$editorSettingsIni = Join-Path $env:LOCALAPPDATA "UnrealEngine\5.8\Saved\Config\WindowsEditor\EditorSettings.ini"
$iniHasParent = $false
if (Test-Path $editorSettingsIni) {
    $rawIni = Get-Content -Raw -Encoding UTF8 $editorSettingsIni
    $escaped = [regex]::Escape($parentDirFwd)
    if ($rawIni -match "(?im)^CreatedProjectPaths=$escaped\s*$") {
        $iniHasParent = $true
    }
}
if ($iniHasParent) {
    Write-Check "OK" "EditorSettings.ini" "CreatedProjectPaths 包含 $parentDirFwd"
} elseif ($Apply) {
    $iniDir = Split-Path -Parent $editorSettingsIni
    New-Item -ItemType Directory -Force -Path $iniDir | Out-Null
    $entryLine = "CreatedProjectPaths=$parentDirFwd"
    if (Test-Path $editorSettingsIni) {
        $lines = [System.Collections.Generic.List[string]](Get-Content -Encoding UTF8 $editorSettingsIni)
        $secIdx = $lines.FindIndex([Predicate[string]]{ param($l) $l.Trim() -eq "[/Script/UnrealEd.EditorSettings]" })
        if ($secIdx -ge 0) {
            $lines.Insert($secIdx + 1, $entryLine)
        } else {
            $lines.Add("")
            $lines.Add("[/Script/UnrealEd.EditorSettings]")
            $lines.Add($entryLine)
        }
        Set-Content -Path $editorSettingsIni -Value $lines -Encoding UTF8
    } else {
        @("[/Script/UnrealEd.EditorSettings]", $entryLine) | Set-Content -Path $editorSettingsIni -Encoding UTF8
    }
    Write-Check "FIX" "EditorSettings.ini" "added $entryLine"
} else {
    Write-Check "WARN" "EditorSettings.ini" "未登记 $parentDirFwd (可用 -Apply 写入)"
}

# 7. Python steeragents client
$pyExe = (Get-Command python -ErrorAction SilentlyContinue).Source
if ($InstallPythonClient) {
    if (-not $SteerAgentsHome) {
        Write-Check "MISS" "Python steeragents" "未找到 SteerAgents 仓库，无法安装"
    } else {
        $clientDir = Join-Path $SteerAgentsHome "client"
        $uvCmd = Get-Command uv -ErrorAction SilentlyContinue
        if ($uvCmd -and $pyExe) {
            & $uvCmd.Source pip install --python $pyExe --no-deps -e $clientDir
        } elseif ($pyExe) {
            & $pyExe -m pip install --no-build-isolation --no-deps -e $clientDir
        }
    }
}

$steerOk = $false
if ($pyExe) {
    & $pyExe -m steeragents --help *> $null
    if ($LASTEXITCODE -eq 0) { $steerOk = $true }
}
if ($steerOk) {
    Write-Check "OK" "Python steeragents" "python -m steeragents 可用 ($pyExe)"
} else {
    Write-Check "WARN" "Python steeragents" "当前 Python 未安装 steeragents (可加 -InstallPythonClient 安装)"
}

Write-Host "=== 检查完成 ===" -ForegroundColor Cyan
