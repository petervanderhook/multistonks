param([switch]$Run)
$ErrorActionPreference='Stop'
& node (Join-Path $PSScriptRoot 'check-native-quote-fee.cjs')
if($LASTEXITCODE -ne 0){throw 'Quote fee source checks failed'}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$buildRoot=Join-Path $PSScriptRoot 'build\quote-fee'
$vendor=Join-Path (Split-Path $PSScriptRoot -Parent) 'vendor'
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /c /Fo"$buildRoot\native-gameplay.obj" "$PSScriptRoot\native-gameplay.cpp"
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Fo"$buildRoot\quote-fee-check.obj" "$buildRoot\quote-fee-check.cpp" /link /OUT:"$buildRoot\quote-fee-check.exe"
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Quote fee compile/check build failed'}
if($Run){& (Join-Path $buildRoot 'quote-fee-check.exe');if($LASTEXITCODE -ne 0){throw 'Quote fee checks failed'}}
