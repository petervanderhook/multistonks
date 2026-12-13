param([switch]$Run)
$ErrorActionPreference='Stop'
& node (Join-Path $PSScriptRoot 'check-native-client-checkpoint-warmup-source.cjs')
if($LASTEXITCODE -ne 0){throw 'Checkpoint warmup/menu paired source guards failed'}
& node (Join-Path $PSScriptRoot 'check-native-client-checkpoint-restored-source.cjs')
if($LASTEXITCODE -ne 0){throw 'Checkpoint restored paired source guards failed'}
& node (Join-Path $PSScriptRoot 'check-client-checkpoint-store-source.cjs')
if($LASTEXITCODE -ne 0){throw 'Checkpoint load DATA fixture generation failed'}
& node (Join-Path $PSScriptRoot 'check-native-client-checkpoint-load-source.cjs')
if($LASTEXITCODE -ne 0){throw 'Checkpoint load paired source guards failed'}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$buildRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'build\client-checkpoint-load'
$vendor=Join-Path (Split-Path $PSScriptRoot -Parent) 'vendor'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /MP4 /wd4005 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /Fo"$buildRoot\\" "$PSScriptRoot\native-client-checkpoint-load.cpp" "$PSScriptRoot\native-client-checkpoint-load-check.cpp" "$PSScriptRoot\native-client-checkpoint-canonical.cpp" "$PSScriptRoot\native-client-checkpoint-restored.cpp" "$PSScriptRoot\client-checkpoint-store.cpp" "$PSScriptRoot\native-client-checkpoint.cpp" "$PSScriptRoot\native-save-witness.cpp" "$PSScriptRoot\native-save-checkpoint.cpp" "$PSScriptRoot\..\client-character\native-wallet-epoch.cpp" "$PSScriptRoot\..\client-character\native-trade-journal.cpp" "$PSScriptRoot\..\client-character\owner-custody-release.cpp" "$PSScriptRoot\..\client-character\client-custody-protocol.cpp" "$PSScriptRoot\..\ledger\shared-stock-custody.cpp" "$PSScriptRoot\..\gameplay\action-json.cpp" "$vendor\YYToolkit\YYTK_Shared_Types.cpp" /link /OUT:"$buildRoot\native-client-checkpoint-load-check.exe" bcrypt.lib user32.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd';[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Client checkpoint load build failed'}
if($Run){& (Join-Path $buildRoot 'native-client-checkpoint-load-check.exe');if($LASTEXITCODE -ne 0){throw 'Client checkpoint load checks failed'}}
