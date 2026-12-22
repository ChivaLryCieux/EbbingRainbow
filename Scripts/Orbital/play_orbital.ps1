$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\Common\_paths.ps1"
$log = Join-Path $LogDir "OrbitalPlay.log"
Start-Process -FilePath $EditorExe -ArgumentList @(
    "`"$UProject`"", '"/Game/Battle/Maps/Lvl_Cosmos"', '-game', '-nosplash', "-abslog=`"$log`""
) -PassThru
