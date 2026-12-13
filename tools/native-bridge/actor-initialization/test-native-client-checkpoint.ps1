param([switch]$Run)
$ErrorActionPreference='Stop'
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$buildRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'build\native-client-checkpoint'
$vendor=Join-Path (Split-Path $PSScriptRoot -Parent) 'vendor'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /Fo"$buildRoot\\" "$PSScriptRoot\native-client-checkpoint.cpp" "$PSScriptRoot\native-client-checkpoint-check.cpp" "$PSScriptRoot\native-save-witness.cpp" "$PSScriptRoot\native-save-checkpoint.cpp" "$PSScriptRoot\..\client-character\native-wallet-epoch.cpp" "$PSScriptRoot\..\client-character\native-trade-journal.cpp" /link /OUT:"$buildRoot\native-client-checkpoint-check.exe" bcrypt.lib user32.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd';[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Client checkpoint checks compile failed'}
if($Run){& (Join-Path $buildRoot 'native-client-checkpoint-check.exe') (Join-Path $buildRoot ('cases-'+[guid]::NewGuid().ToString('N')));if($LASTEXITCODE -ne 0){throw 'Client checkpoint checks failed'}}
