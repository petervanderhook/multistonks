param([switch]$Run)
$ErrorActionPreference='Stop'
& node (Join-Path $PSScriptRoot 'check-guest-company-delete.cjs')
if($LASTEXITCODE -ne 0){throw 'Original company deletion boundary check failed'}
$bridge=Split-Path $PSScriptRoot -Parent
$buildRoot=Join-Path $bridge 'build/guest-company-delete-check'
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC/Auxiliary/Build/vcvars64.bat'
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Fo"$buildRoot\\" "$buildRoot\check.cpp" /link /OUT:"$buildRoot\check.exe"
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Company deletion policy compilation failed'}
if($Run){& (Join-Path $buildRoot 'check.exe');if($LASTEXITCODE -ne 0){throw 'Company deletion policy checks failed'}}
