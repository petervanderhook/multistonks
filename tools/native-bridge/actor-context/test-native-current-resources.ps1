param([switch]$Run)
$ErrorActionPreference='Stop'
$build=Join-Path $PSScriptRoot '../build/current-resources'
$bridge=Split-Path $PSScriptRoot -Parent
New-Item -ItemType Directory -Force -Path $build | Out-Null
$batch=@"
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridge\vendor" /c "$PSScriptRoot\native-context-resource-snapshot.cpp" "$PSScriptRoot\native-private-resources.cpp" /Fo"$build\\"
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridge\vendor" "$PSScriptRoot\native-current-resource-check.cpp" "$PSScriptRoot\native-current-resource-data.cpp" "$PSScriptRoot\native-private-resources-data.cpp" "$PSScriptRoot\native-actor-cell-frame-data.cpp" "$bridge\actor-initialization\host-opening.cpp" /Fo"$build\\" /link /OUT:"$build\native-current-resource-check.exe" bcrypt.lib user32.lib
exit /b %errorlevel%
"@
$cmd=Join-Path $build 'compile.cmd';[IO.File]::WriteAllText($cmd,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $cmd
if($LASTEXITCODE -ne 0){throw 'CURRENT resources focused compile failed'}
if($Run){& (Join-Path $build 'native-current-resource-check.exe');if($LASTEXITCODE -ne 0){throw 'CURRENT resource DATA checks failed'}}
