param([switch]$Run,[string]$FixtureRoot)
$ErrorActionPreference='Stop'
$build=Join-Path $PSScriptRoot 'build/host-origin'
$bridge=Split-Path $PSScriptRoot -Parent
New-Item -ItemType Directory -Force -Path $build | Out-Null
$batch=@"
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridge\vendor" "$PSScriptRoot\native-host-origin.cpp" "$PSScriptRoot\native-host-origin-store.cpp" "$PSScriptRoot\native-retirement-store.cpp" "$bridge\actor-initialization\host-opening.cpp" "$PSScriptRoot\native-host-origin-check.cpp" /Fo"$build\\" /link /OUT:"$build\native-host-origin-check.exe" user32.lib bcrypt.lib
exit /b %errorlevel%
"@
$cmd=Join-Path $build 'check.cmd'
[IO.File]::WriteAllText($cmd,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $cmd
if($LASTEXITCODE -ne 0){throw 'Host origin compile failed'}
if($Run){if($FixtureRoot){& (Join-Path $build 'native-host-origin-check.exe') $FixtureRoot}else{& (Join-Path $build 'native-host-origin-check.exe')};if($LASTEXITCODE -ne 0){throw 'Host origin checks failed'}}
