# Scripts/Common/_paths.ps1 —— 截图/烟测/交接脚本共用的路径解析。
# 目标：任意机器、任意盘符、任意目录都能跑，脚本里不再出现绝对路径。
# 用法：非 Common 子目录脚本 param 块之后写一行    . "$PSScriptRoot\..\Common\_paths.ps1"
#       之后可直接用 $Proj / $UProject / $UE / $EditorExe / $EditorCmdExe / $BuildBat / $UEPythonExe / $SteerAgentsHome / $Screenshots / $LogFile

$ScriptsDir  = Split-Path -Parent $PSScriptRoot       # Scripts 目录 = Common 的上一级
$Proj        = Split-Path -Parent $ScriptsDir         # 工程根 = Scripts 的上一级
$UProject    = Join-Path $Proj "EbbingRainbow.uproject"
$Screenshots = Join-Path $Proj "Saved\Screenshots"
$LogDir      = Join-Path $Proj "Saved\Logs"
$LogFile     = Join-Path $LogDir "EbbingRainbow.log"

if (-not (Test-Path $UProject)) {
    throw "找不到工程文件：$UProject（Scripts/ 必须位于工程根目录下）"
}

function Test-UERoot([string]$Dir) {
    if (-not $Dir) { return $false }
    return (Test-Path (Join-Path $Dir "Engine\Binaries\Win64\UnrealEditor.exe"))
}

function Get-UERoot {
    # 1) 环境变量 UE_ROOT
    if ($env:UE_ROOT -and (Test-UERoot $env:UE_ROOT)) {
        return (Resolve-Path $env:UE_ROOT).Path
    }

    # 2) Epic Launcher 安装清单 C:\ProgramData\Epic\UnrealEngineLauncher\LauncherInstalled.dat
    $launcherDat = Join-Path $env:ProgramData "Epic\UnrealEngineLauncher\LauncherInstalled.dat"
    if (Test-Path $launcherDat) {
        try {
            $json = Get-Content -Raw -Encoding UTF8 $launcherDat | ConvertFrom-Json
            foreach ($item in $json.InstallationList) {
                if (($item.AppName -eq "UE_5.8" -or $item.ArtifactId -eq "UE_5.8") -and (Test-UERoot $item.InstallLocation)) {
                    return (Resolve-Path $item.InstallLocation).Path
                }
            }
        } catch { }
    }

    # 3) Windows 注册表 (Stock 5.8 / 自定义 Builds)
    foreach ($regPath in @("HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.8", "HKLM:\SOFTWARE\WOW6432Node\EpicGames\Unreal Engine\5.8")) {
        if (Test-Path $regPath) {
            try {
                $instDir = (Get-ItemProperty -Path $regPath -Name "InstalledDirectory" -ErrorAction SilentlyContinue).InstalledDirectory
                if (Test-UERoot $instDir) { return (Resolve-Path $instDir).Path }
            } catch { }
        }
    }
    $buildsReg = "HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds"
    if (Test-Path $buildsReg) {
        try {
            $props = Get-ItemProperty -Path $buildsReg
            foreach ($p in $props.PSObject.Properties) {
                if ($p.Name -notmatch '^PS' -and ($p.Value -is [string]) -and ($p.Value -match '5\.8') -and (Test-UERoot $p.Value)) {
                    return (Resolve-Path $p.Value).Path
                }
            }
        } catch { }
    }

    # 4) 仓库根 steeragents.toml 的 [engine] editor_cmd（若未注释且有效）
    $toml = Join-Path $Proj "steeragents.toml"
    if (Test-Path $toml) {
        $m = Select-String -Path $toml -Pattern '^\s*editor_cmd\s*=\s*"([^"]+)"' | Select-Object -First 1
        if ($m) {
            $exe = $m.Matches[0].Groups[1].Value -replace '/', '\'
            if (Test-Path $exe) {
                # ...\<UE>\Engine\Binaries\Win64\UnrealEditor.exe 向上四层就是引擎根
                return (Split-Path -Parent (Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $exe))))
            }
        }
    }

    # 5) 常见安装位置兜底
    foreach ($g in @(
        "C:\Program Files\Epic Games\UE_5.8",
        "D:\UE_5.8",
        "E:\UE_5.8",
        "C:\UE_5.8"
    )) {
        if (Test-UERoot $g) { return $g }
    }
    throw "找不到 UE 5.8 引擎根目录。请设置环境变量 UE_ROOT，或运行 Scripts/Common/setup_machine.ps1。"
}

function Get-SteerAgentsHome {
    $candidates = @()
    if ($env:STEERAGENTS_HOME) { $candidates += $env:STEERAGENTS_HOME }
    $candidates += (Join-Path $Proj "SteerAgents")
    $candidates += (Join-Path (Split-Path -Parent $Proj) "SteerAgents")
    foreach ($c in $candidates) {
        if ($c -and (Test-Path (Join-Path $c "SteerAgents.uplugin"))) {
            return (Resolve-Path $c).Path
        }
    }
    return $null
}

$UE              = Get-UERoot
$EditorExe       = Join-Path $UE "Engine\Binaries\Win64\UnrealEditor.exe"
$EditorCmdExe    = Join-Path $UE "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$BuildBat        = Join-Path $UE "Engine\Build\BatchFiles\Build.bat"
$UEPythonExe     = Join-Path $UE "Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
$SteerAgentsHome = Get-SteerAgentsHome
