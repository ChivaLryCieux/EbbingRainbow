# Start a standalone interactive instance. A zero seed rolls a new floor.
param([int]$Seed = 0)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\Common\_paths.ps1"
$map = '/Game/Battle/Maps/Lvl_Sanctum'
if ($Seed -ne 0) { $map += "?SanctumSeed=$Seed" }
Start-Process -FilePath $EditorExe -ArgumentList @(
    "`"$UProject`"", "`"$map`"", '-game', '-nosplash', "-abslog=`"$LogDir\SanctumPlay.log`""
) -PassThru
