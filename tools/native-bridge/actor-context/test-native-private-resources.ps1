param([switch]$Run)
$ErrorActionPreference='Stop'
$build=Join-Path $PSScriptRoot '../build/private-resources'
$bridge=Split-Path $PSScriptRoot -Parent
New-Item -ItemType Directory -Force -Path $build | Out-Null
$batch=@"
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridge\vendor" /c "$PSScriptRoot\native-private-resources.cpp" /Fo"$build\native-private-resources.obj"
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridge\vendor" /c "$PSScriptRoot\native-private-resources-data.cpp" /Fo"$build\native-private-resources-data.obj"
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridge\vendor" "$PSScriptRoot\native-private-resources-check.cpp" "$bridge\actor-initialization\host-opening.cpp" "$PSScriptRoot\native-current-resource-data.cpp" "$PSScriptRoot\native-actor-cell-frame-data.cpp" "$build\native-private-resources-data.obj" /Fo"$build\\" /link /OUT:"$build\native-private-resources-check.exe" bcrypt.lib user32.lib
exit /b %errorlevel%
"@
$cmd=Join-Path $build 'compile.cmd'
[IO.File]::WriteAllText($cmd,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $cmd
if($LASTEXITCODE -ne 0){throw 'Private resource production/fixture compile failed'}
if($Run){& (Join-Path $build 'native-private-resources-check.exe');if($LASTEXITCODE -ne 0){throw 'Private resource checks failed'}}
