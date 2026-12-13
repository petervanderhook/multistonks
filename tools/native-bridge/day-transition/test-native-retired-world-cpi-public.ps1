param([switch]$Run)
$ErrorActionPreference='Stop'
& node (Join-Path $PSScriptRoot 'check-native-retired-world-cpi-public-source.cjs')
if($LASTEXITCODE -ne 0){throw 'Public retired CPI paired native guards failed'}
$buildRoot=Join-Path $PSScriptRoot 'build/retired-cpi-public'
$bridge=Split-Path $PSScriptRoot -Parent
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridge\vendor" /c "$PSScriptRoot\native-retired-world-cpi-public.cpp" /Fo"$buildRoot\native-retired-world-cpi-public.obj"
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /DSTONKS_RETIRED_PUBLIC_CPI_DATA_ONLY /DSTONKS_RETIRED_CALENDAR_DATA_ONLY /I"$bridge\vendor" "$PSScriptRoot\native-retired-world-cpi-public.cpp" "$PSScriptRoot\native-retired-world-calendar.cpp" "$bridge\actor-retirement\native-retirement-store.cpp" "$PSScriptRoot\native-retired-world-cpi-public-check.cpp" /Fo"$buildRoot\\" /link /OUT:"$buildRoot\native-retired-world-cpi-public-check.exe" user32.lib bcrypt.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Public retired CPI production/DATA compile failed'}
if($Run){& (Join-Path $buildRoot 'native-retired-world-cpi-public-check.exe');if($LASTEXITCODE -ne 0){throw 'Public retired CPI DATA checks failed'}}
