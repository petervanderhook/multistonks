param([switch]$Run)
$ErrorActionPreference='Stop'
& node (Join-Path $PSScriptRoot 'check-native-self-debt-probe.cjs')
if($LASTEXITCODE -ne 0){throw 'Paired self-debt source guards failed'}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$buildRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'build\self-debt-probe'
$vendor=Join-Path (Split-Path $PSScriptRoot -Parent) 'vendor'
New-Item -ItemType Directory -Force $buildRoot | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /c "$PSScriptRoot\native-self-debt-probe.cpp" /Fo"$buildRoot\native-self-debt-probe.obj"
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX "$PSScriptRoot\native-self-debt-probe-check.cpp" /Fo"$buildRoot\native-self-debt-probe-check.obj" /Fe"$buildRoot\native-self-debt-probe-check.exe"
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Self debt production/policy build failed'}
if($Run){& (Join-Path $buildRoot 'native-self-debt-probe-check.exe');if($LASTEXITCODE -ne 0){throw 'Self debt routing checks failed'}}
