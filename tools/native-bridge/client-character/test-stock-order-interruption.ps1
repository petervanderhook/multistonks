param([switch]$Run)
$ErrorActionPreference='Stop'
$base=Split-Path $PSScriptRoot -Parent
& node (Join-Path $PSScriptRoot 'check-native-trade-journal.cjs')
if($LASTEXITCODE -ne 0){throw 'Production writer fixture generation failed'}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$buildRoot=Join-Path $base 'build\stock-interruption'
$vendor=Join-Path $base 'vendor'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /MP4 /wd4005 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /Fo"$buildRoot\\" "$PSScriptRoot\stock-order-interruption-check.cpp" "$PSScriptRoot\stock-order-interruption.cpp" "$PSScriptRoot\native-checkpoint-journals.cpp" "$PSScriptRoot\native-wallet-epoch.cpp" "$PSScriptRoot\native-trade-journal.cpp" "$PSScriptRoot\client-custody-protocol.cpp" "$base\ledger\shared-stock-custody.cpp" "$base\gameplay\action-json.cpp" "$vendor\YYToolkit\YYTK_Shared_Types.cpp" /link /OUT:"$buildRoot\check.exe" bcrypt.lib user32.lib
exit /b %errorlevel%
"@
$command=Join-Path $buildRoot 'check.cmd';[IO.File]::WriteAllText($command,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $command
if($LASTEXITCODE -ne 0){throw 'Stock interruption check compilation failed'}
if($Run){& (Join-Path $buildRoot 'check.exe') (Join-Path $buildRoot ('cases-'+[guid]::NewGuid().ToString('N')));if($LASTEXITCODE -ne 0){throw 'Stock interruption checks failed'}}
