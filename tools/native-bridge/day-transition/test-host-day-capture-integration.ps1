param([switch]$Run)
$ErrorActionPreference='Stop'
& node (Join-Path $PSScriptRoot 'check-host-day-capture-integration.cjs')
if($LASTEXITCODE -ne 0){throw 'Host day integration fixture generation failed'}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC/Auxiliary/Build/vcvars64.bat'
$buildRoot=Join-Path $PSScriptRoot 'build/host-day-integration'
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /Fo"$buildRoot\\" "$buildRoot\integration-check.cpp" /link /OUT:"$buildRoot\integration-check.exe"
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Host day integration compile failed'}
if($Run){& (Join-Path $buildRoot 'integration-check.exe');if($LASTEXITCODE -ne 0){throw 'Host day integration checks failed'}}
