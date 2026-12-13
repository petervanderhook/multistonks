param([switch]$Run)
$ErrorActionPreference='Stop'
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$buildRoot=Join-Path $PSScriptRoot 'build\trade-wallet'
$vendor=Join-Path (Split-Path $PSScriptRoot -Parent) 'vendor'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
& node (Join-Path $PSScriptRoot 'check-wallet-frontier-source.cjs')
if($LASTEXITCODE -ne 0){throw 'Wallet frontier source checks failed'}
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /Fo"$buildRoot\\" "$PSScriptRoot\native-client-trade-wallet-check.cpp" "$PSScriptRoot\native-trade-journal.cpp" "$PSScriptRoot\native-wallet-epoch.cpp" "$vendor\YYToolkit\YYTK_Shared_Types.cpp" /link /OUT:"$buildRoot\native-client-trade-wallet-check.exe" user32.lib bcrypt.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Native trade wallet checks build failed' }
if ($Run) { & (Join-Path $buildRoot 'native-client-trade-wallet-check.exe'); if ($LASTEXITCODE -ne 0) { throw 'Native trade wallet checks failed' } }
