param([switch]$Run)
$ErrorActionPreference='Stop'
$build=Join-Path $PSScriptRoot '../build/context-resource-snapshot'
$bridge=Split-Path $PSScriptRoot -Parent
New-Item -ItemType Directory -Force -Path $build | Out-Null
$batch=@"
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridge\vendor" /c "$PSScriptRoot\native-context-resource-snapshot.cpp" /Fo"$build\native-context-resource-snapshot.obj"
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridge\vendor" "$PSScriptRoot\native-context-resource-snapshot-check.cpp" /Fo"$build\native-context-resource-snapshot-check.obj" /link /OUT:"$build\native-context-resource-snapshot-check.exe" user32.lib
exit /b %errorlevel%
"@
$cmd=Join-Path $build 'compile.cmd'
[IO.File]::WriteAllText($cmd,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $cmd
if($LASTEXITCODE -ne 0){throw 'Native resource snapshot production compile failed'}
if($Run){& (Join-Path $build 'native-context-resource-snapshot-check.exe');if($LASTEXITCODE -ne 0){throw 'Resource snapshot DATA checks failed'}}
