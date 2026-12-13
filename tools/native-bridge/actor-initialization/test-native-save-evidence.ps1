param([string]$ToolchainRoot='', [switch]$Run)
$ErrorActionPreference='Stop'
if (!$ToolchainRoot) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) { throw 'MSVC toolchain missing' }
$buildRoot=Join-Path $PSScriptRoot 'build\native-save-evidence'
$bridge=Split-Path $PSScriptRoot -Parent
$vendor=Join-Path (Split-Path $PSScriptRoot -Parent) 'vendor'
$clientCharacter=Join-Path (Split-Path $PSScriptRoot -Parent) 'client-character'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /Gy /W4 /WX /DSTONKS_NATIVE_SAVE_EVIDENCE_CHECK /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /Fo"$buildRoot\\" "$PSScriptRoot\native-save-evidence.cpp" "$PSScriptRoot\native-save-evidence-check.cpp" "$PSScriptRoot\native-client-checkpoint.cpp" "$PSScriptRoot\native-host-checkpoint.cpp" "$bridge\gameplay\native-client-world-codec.cpp" "$PSScriptRoot\native-save-checkpoint.cpp" "$PSScriptRoot\native-save-witness.cpp" "$PSScriptRoot\native-world-witness.cpp" "$PSScriptRoot\host-opening.cpp" "$clientCharacter\native-wallet-epoch.cpp" "$clientCharacter\native-trade-journal.cpp" "$vendor\YYToolkit\YYTK_Shared_Types.cpp" /link /OPT:REF /OUT:"$buildRoot\native-save-evidence-check.exe" user32.lib
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /Fo"$buildRoot\\" "$PSScriptRoot\native-creation-custody-check.cpp" /link /OUT:"$buildRoot\native-creation-custody-check.exe"
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile-check.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Native save adapter check build failed' }
if ($Run) {
    & (Join-Path $buildRoot 'native-save-evidence-check.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Native save adapter routing checks failed' }
    & (Join-Path $buildRoot 'native-creation-custody-check.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Native creation custody flow failed' }
}
