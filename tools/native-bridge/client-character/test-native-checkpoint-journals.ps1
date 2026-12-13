param([switch]$Run)
$ErrorActionPreference='Stop'
$nativeRoot=Split-Path $PSScriptRoot -Parent
$buildRoot=Join-Path $nativeRoot 'build\checkpoint-journals'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$vendor=Join-Path $nativeRoot 'vendor'
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /D STONKS_CHECKPOINT_JOURNALS_CHECK /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /Fo"$buildRoot\\" "$PSScriptRoot\native-checkpoint-journals.cpp" "$PSScriptRoot\native-checkpoint-journals-check.cpp" "$PSScriptRoot\native-trade-journal.cpp" /link /OUT:"$buildRoot\check.exe" bcrypt.lib user32.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Journal inventory compile failed'}
if($Run){
    $fixtures=Join-Path $buildRoot ('cases-'+[Guid]::NewGuid().ToString('N'))
    $actual=Join-Path $nativeRoot 'build\p\s-w12-guest15\trade-state'
    & (Join-Path $buildRoot 'check.exe') $fixtures $actual
    if($LASTEXITCODE -ne 0){throw 'Journal inventory checks failed'}
}
