param([switch]$Run)
$ErrorActionPreference='Stop'
$bridge=Split-Path $PSScriptRoot -Parent
$out=Join-Path $bridge 'build/mp-title-load-check'
New-Item -ItemType Directory -Path $out -Force | Out-Null
& node (Join-Path $PSScriptRoot 'check-native-title-load-route.cjs')
if($LASTEXITCODE -ne 0){throw 'Native title route source/UI checks failed'}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC/Auxiliary/Build/vcvars64.bat'
$vendor=Join-Path $bridge 'vendor'
$sources=@((Join-Path $PSScriptRoot 'native-multiplayer-load-guard.cpp'),(Join-Path $PSScriptRoot 'native-client-rejoin.cpp'),(Join-Path $bridge 'actor-initialization/native-multiplayer-profile.cpp'),(Join-Path $bridge 'src/bridge.cpp'))
$sourceArgs=($sources | ForEach-Object {'"'+$_+'"'}) -join ' '
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /Od /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /c /Fo"$out\\" $sourceArgs
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /Fo"$out\\" "$out/title-load-route-check.cpp" /link /OUT:"$out/title-load-route-check.exe"
exit /b %errorlevel%
"@
$file=Join-Path $out 'check.cmd'
[IO.File]::WriteAllText($file,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $file
if($LASTEXITCODE -ne 0){throw 'Native title route compile failed'}
if($Run){& (Join-Path $out 'title-load-route-check.exe');if($LASTEXITCODE -ne 0){throw 'Native title route fixture failed'}}
