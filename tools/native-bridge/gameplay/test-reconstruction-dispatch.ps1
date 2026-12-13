param([switch]$Run)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'build/reconstruction-dispatch'
New-Item -ItemType Directory -Path $out -Force | Out-Null
& node (Join-Path $PSScriptRoot 'check-reconstruction-dispatch.cjs')
if($LASTEXITCODE -ne 0){throw 'Reconstruction source guards failed'}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC/Auxiliary/Build/vcvars64.bat'
$vendor=Join-Path $root 'vendor'
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /Od /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /c /Fo"$out\\" "$PSScriptRoot/native-client-world.cpp" "$root/src/bridge.cpp"
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /Fo"$out\\" "$out/reconstruction-dispatch-check.cpp" /link /OUT:"$out/reconstruction-dispatch-check.exe"
exit /b %errorlevel%
"@
$file=Join-Path $out 'check.cmd'
[IO.File]::WriteAllText($file,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $file
if($LASTEXITCODE -ne 0){throw 'Reconstruction compile failed'}
if($Run){& (Join-Path $out 'reconstruction-dispatch-check.exe');if($LASTEXITCODE -ne 0){throw 'Reconstruction DATA fixture failed'}}
