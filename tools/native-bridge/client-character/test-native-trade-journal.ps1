param([switch]$Run)
$ErrorActionPreference='Stop'
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$buildRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'build\native-trade-journal'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
& node (Join-Path $PSScriptRoot 'check-native-trade-journal.cjs')
if($LASTEXITCODE -ne 0){throw 'Native journal production-writer fixture generation failed'}
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /Fo"$buildRoot\\" "$PSScriptRoot\native-trade-journal.cpp" "$buildRoot\native-trade-journal-check.cpp" /link /OUT:"$buildRoot\native-trade-journal-check.exe"
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Native journal checks compile failed'}
if($Run){& (Join-Path $buildRoot 'native-trade-journal-check.exe');if($LASTEXITCODE -ne 0){throw 'Native journal checks failed'}}
