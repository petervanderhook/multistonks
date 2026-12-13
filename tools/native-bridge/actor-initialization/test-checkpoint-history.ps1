param([switch]$Run)
$ErrorActionPreference='Stop'
& node (Join-Path $PSScriptRoot 'check-client-checkpoint-store-source.cjs')
if($LASTEXITCODE -ne 0){throw 'History fixture generation failed'}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$base=Split-Path $PSScriptRoot -Parent
$buildRoot=Join-Path $base 'build\checkpoint-history'
$vendor=Join-Path $base 'vendor'
[void][IO.Directory]::CreateDirectory($buildRoot)
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /Fo"$buildRoot\\" "$PSScriptRoot\checkpoint-history-check.cpp" "$PSScriptRoot\native-client-checkpoint.cpp" "$PSScriptRoot\native-save-witness.cpp" "$PSScriptRoot\native-save-checkpoint.cpp" "$base\client-character\native-wallet-epoch.cpp" "$base\client-character\native-trade-journal.cpp" /link /OUT:"$buildRoot\checkpoint-history-check.exe" bcrypt.lib user32.lib
exit /b %errorlevel%
"@
$command=Join-Path $buildRoot 'check.cmd';[IO.File]::WriteAllText($command,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $command
if($LASTEXITCODE -ne 0){throw 'Checkpoint history compile failed'}
if($Run){& (Join-Path $buildRoot 'checkpoint-history-check.exe') (Join-Path $buildRoot ('cases-'+[guid]::NewGuid().ToString('N')));if($LASTEXITCODE -ne 0){throw 'Checkpoint history checks failed'}}
