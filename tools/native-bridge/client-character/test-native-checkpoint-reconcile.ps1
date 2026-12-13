param([switch]$Run)
$ErrorActionPreference='Stop'
& node (Join-Path $PSScriptRoot 'check-native-checkpoint-reconcile-source.cjs')
if($LASTEXITCODE -ne 0){throw 'Native checkpoint coordinator source/fixture generation failed'}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$nativeRoot=Split-Path $PSScriptRoot -Parent
$buildRoot=Join-Path $nativeRoot 'build\native-checkpoint-reconcile'
$vendor=Join-Path $nativeRoot 'vendor'
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /I"$vendor" /c /Fo"$buildRoot\\" "$nativeRoot\ledger\shared-stock-custody.cpp"
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /c /Fo"$buildRoot\\" "$PSScriptRoot\native-checkpoint-reconcile-session.cpp"
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /Fo"$buildRoot\\" "$PSScriptRoot\native-checkpoint-reconcile.cpp" "$PSScriptRoot\native-checkpoint-reconcile-check.cpp" "$PSScriptRoot\client-checkpoint-reconcile.cpp" "$PSScriptRoot\client-checkpoint-reconcile-history.cpp" "$PSScriptRoot\owner-custody-release.cpp" "$PSScriptRoot\client-custody-protocol.cpp" "$PSScriptRoot\native-trade-journal.cpp" "$PSScriptRoot\native-wallet-epoch.cpp" "$nativeRoot\actor-initialization\client-checkpoint-store.cpp" "$nativeRoot\actor-initialization\native-client-checkpoint.cpp" "$nativeRoot\actor-initialization\native-save-witness.cpp" "$nativeRoot\actor-initialization\native-save-checkpoint.cpp" "$nativeRoot\gameplay\native-client-world-codec.cpp" "$nativeRoot\src\native-client-permit.cpp" "$nativeRoot\gameplay\action-json.cpp" "$buildRoot\issuer-fixture.cpp" "$buildRoot\shared-stock-custody.obj" /link /OUT:"$buildRoot\native-checkpoint-reconcile-check.exe" bcrypt.lib user32.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd';[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Native checkpoint coordinator compilation failed'}
if($Run){& (Join-Path $buildRoot 'native-checkpoint-reconcile-check.exe');if($LASTEXITCODE -ne 0){throw 'Native checkpoint coordinator checks failed'}}


