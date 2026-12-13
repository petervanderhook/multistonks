param([switch]$Run)
$ErrorActionPreference='Stop'
$buildRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'build/unowned-company-removal'
New-Item -ItemType Directory -Path $buildRoot -Force|Out-Null
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC/Auxiliary/Build/vcvars64.bat'
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /Fo"$buildRoot\\" "$PSScriptRoot\unowned-company-removal-check.cpp" /link /OUT:"$buildRoot\unowned-company-removal-check.exe"
exit /b %errorlevel%
"@
$command=Join-Path $buildRoot 'check.cmd';[IO.File]::WriteAllText($command,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $command
if($LASTEXITCODE -ne 0){throw 'Unowned company-removal check compilation failed'}
if($Run){& (Join-Path $buildRoot 'unowned-company-removal-check.exe');if($LASTEXITCODE -ne 0){throw 'Unowned company-removal checks failed'}}
