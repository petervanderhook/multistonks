param([switch]$Run,[string]$FixtureRoot)
$ErrorActionPreference='Stop'
$buildRoot=Join-Path $PSScriptRoot 'build'
$bridge=Split-Path $PSScriptRoot -Parent
New-Item -ItemType Directory -Force -Path $buildRoot | Out-Null
$batch=@"
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridge\vendor" /c "$PSScriptRoot\native-retirement.cpp" /Fo"$buildRoot\native-retirement.obj"
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridge\vendor" "$PSScriptRoot\native-retirement-store.cpp" "$PSScriptRoot\native-retirement-check.cpp" /Fo"$buildRoot\\" /link /OUT:"$buildRoot\native-retirement-check.exe" user32.lib bcrypt.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Retirement production/fixture compile failed'}
if($Run){if($FixtureRoot){& (Join-Path $buildRoot 'native-retirement-check.exe') $FixtureRoot}else{& (Join-Path $buildRoot 'native-retirement-check.exe')};if($LASTEXITCODE -ne 0){throw 'Retirement checks failed'}}
