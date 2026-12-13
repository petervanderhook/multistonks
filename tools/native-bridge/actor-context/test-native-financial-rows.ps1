param([switch]$Run)
$ErrorActionPreference='Stop'
$build=Join-Path $PSScriptRoot '../build/financial-row-inspection'
$bridge=Split-Path $PSScriptRoot -Parent
New-Item -ItemType Directory -Force -Path $build | Out-Null
$batch=@"
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridge\vendor" /c "$PSScriptRoot\native-context-resource-snapshot.cpp" /Fo"$build\native-context-resource-snapshot.obj"
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridge\vendor" "$PSScriptRoot\native-financial-row-check.cpp" /Fo"$build\native-financial-row-check.obj" /link /OUT:"$build\native-financial-row-check.exe" user32.lib
exit /b %errorlevel%
"@
[IO.File]::WriteAllText((Join-Path $build 'compile.cmd'),$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c (Join-Path $build 'compile.cmd')
if($LASTEXITCODE -ne 0){throw 'Financial row inspector compile failed'}
if($Run){& (Join-Path $build 'native-financial-row-check.exe');if($LASTEXITCODE -ne 0){throw 'Financial metadata DATA checks failed'}}
