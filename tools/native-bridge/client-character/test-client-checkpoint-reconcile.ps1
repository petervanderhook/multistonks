param([switch]$Run)
$ErrorActionPreference='Stop'
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$nativeRoot=Split-Path $PSScriptRoot -Parent
$buildRoot=Join-Path $nativeRoot 'build\client-checkpoint-reconcile'
$vendor=Join-Path $nativeRoot 'vendor'
& node (Join-Path $PSScriptRoot 'check-client-checkpoint-reconcile.cjs')
if($LASTEXITCODE -ne 0){throw 'Checkpoint comparison fixture generation failed'}
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /Fo"$buildRoot\\" "$PSScriptRoot\client-checkpoint-reconcile.cpp" "$buildRoot\check.cpp" "$PSScriptRoot\native-trade-journal.cpp" "$PSScriptRoot\native-wallet-epoch.cpp" "$nativeRoot\actor-initialization\native-client-checkpoint.cpp" "$nativeRoot\actor-initialization\native-save-witness.cpp" "$nativeRoot\actor-initialization\native-save-checkpoint.cpp" /link /OUT:"$buildRoot\check.exe" bcrypt.lib user32.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Checkpoint comparison compilation failed'}
if($Run){& (Join-Path $buildRoot 'check.exe');if($LASTEXITCODE -ne 0){throw 'Checkpoint comparison checks failed'}}
