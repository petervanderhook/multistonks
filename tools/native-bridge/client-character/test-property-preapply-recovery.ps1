param([switch]$Run)
$ErrorActionPreference='Stop'
$bridgeRoot=Split-Path $PSScriptRoot -Parent
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC/Auxiliary/Build/vcvars64.bat'
$buildRoot=Join-Path $bridgeRoot 'build/property-preapply-recovery'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /Fo"$buildRoot\\" "$PSScriptRoot\property-preapply-recovery-check.cpp" /link /OUT:"$buildRoot\property-preapply-recovery-check.exe"
exit /b %errorlevel%
"@
$file=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($file,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $file
if($LASTEXITCODE-ne0){throw 'Property pre-apply recovery build failed'}
if($Run){& (Join-Path $buildRoot 'property-preapply-recovery-check.exe');if($LASTEXITCODE-ne0){throw 'Property pre-apply recovery checks failed'}}
