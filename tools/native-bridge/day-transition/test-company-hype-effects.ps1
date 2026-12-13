param([switch]$Run,[switch]$Strict)
$ErrorActionPreference='Stop'
$buildRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'build/world-producer'
$fpFlags=if($Strict){'/fp:strict'}else{''}
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX $fpFlags "$PSScriptRoot\company-hype-effects.cpp" "$PSScriptRoot\company-hype-effects-check.cpp" /Fo"$buildRoot\\" /link /OUT:"$buildRoot\company-hype-effects-check.exe"
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check-hype.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Detached company hype-stage compile failed'}
if($Run){& (Join-Path $buildRoot 'company-hype-effects-check.exe');if($LASTEXITCODE -ne 0){throw 'Detached company hype-stage checks failed'}}
