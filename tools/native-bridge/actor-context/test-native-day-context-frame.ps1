param([switch]$Run)
$ErrorActionPreference='Stop'
$buildRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'build\day-context-frame'
$vendor=Join-Path (Split-Path $PSScriptRoot -Parent) 'vendor'
New-Item -ItemType Directory -Force $buildRoot | Out-Null
$batch=@"
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /c "$PSScriptRoot\native-day-context-frame.cpp" /Fo"$buildRoot\native-day-context-frame.obj"
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /c "$PSScriptRoot\native-day-context-frame-data.cpp" /Fo"$buildRoot\native-day-context-frame-data.obj"
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" "$PSScriptRoot\native-day-context-frame-check.cpp" "$buildRoot\native-day-context-frame-data.obj" "$PSScriptRoot\native-actor-cell-frame-data.cpp" "$PSScriptRoot\..\actor-initialization\host-opening.cpp" /Fo"$buildRoot\\" /link /OUT:"$buildRoot\native-day-context-frame-check.exe" bcrypt.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd';[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Day context-frame focused compile failed'}
if($Run){& (Join-Path $buildRoot 'native-day-context-frame-check.exe');if($LASTEXITCODE -ne 0){throw 'Day context-frame DATA checks failed'}}
