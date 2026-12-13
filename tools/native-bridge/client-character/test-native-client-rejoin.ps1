param([switch]$Run)
$ErrorActionPreference='Stop'
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$buildRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'build\native-client-rejoin'
$vendor=Join-Path (Split-Path $PSScriptRoot -Parent) 'vendor'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
& node (Join-Path $PSScriptRoot 'check-native-client-rejoin-source.cjs')
if($LASTEXITCODE -ne 0){throw 'Native rejoin source checks failed'}
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /Gy /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /Fo"$buildRoot\\" /c "$PSScriptRoot\native-client-rejoin-preflight.cpp" "$PSScriptRoot\native-client-rejoin-check.cpp" "$PSScriptRoot\..\gameplay\native-client-world-codec.cpp"
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /Fo"$buildRoot\\" "$buildRoot\rejoin-lease-check.cpp" /link /OUT:"$buildRoot\rejoin-lease-check.exe"
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /Gy /W4 /WX /Fo"$buildRoot\\" /c "$PSScriptRoot\..\ledger\shared-stock-custody.cpp"
if errorlevel 1 exit /b %errorlevel%
link.exe /nologo /OPT:REF /OUT:"$buildRoot\native-client-rejoin-check.exe" "$buildRoot\native-client-rejoin-preflight.obj" "$buildRoot\native-client-rejoin-check.obj" "$buildRoot\native-client-world-codec.obj" "$buildRoot\shared-stock-custody.obj" user32.lib bcrypt.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd';[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Native rejoin preflight compile failed'}
if($Run){& (Join-Path $buildRoot 'native-client-rejoin-check.exe') (Join-Path $buildRoot ('cases-'+[guid]::NewGuid().ToString('N')));if($LASTEXITCODE -ne 0){throw 'Native rejoin preflight checks failed'};& (Join-Path $buildRoot 'rejoin-lease-check.exe');if($LASTEXITCODE -ne 0){throw 'Native rejoin lease/witness checks failed'}}
