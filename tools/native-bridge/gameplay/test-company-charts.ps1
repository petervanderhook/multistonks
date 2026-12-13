param([switch]$Run)
$ErrorActionPreference='Stop'
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC/Auxiliary/Build/vcvars64.bat'
$vendor=Join-Path (Split-Path $PSScriptRoot -Parent) 'vendor'
$output=Join-Path $PSScriptRoot 'build/company-charts'
New-Item -ItemType Directory -Path $output -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /MP4 /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /Fo"$output\\" "$PSScriptRoot\company-charts-data.cpp" "$PSScriptRoot\company-charts-check.cpp" "$PSScriptRoot\native-client-world-codec.cpp" /link /OUT:"$output\company-charts-check.exe"
exit /b %errorlevel%
"@
$command=Join-Path $output 'compile.cmd'
[IO.File]::WriteAllText($command,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $command
if($LASTEXITCODE -ne 0){throw 'Company charts build failed'}
if($Run){& (Join-Path $output 'company-charts-check.exe');if($LASTEXITCODE -ne 0){throw 'Company charts checks failed'}}
