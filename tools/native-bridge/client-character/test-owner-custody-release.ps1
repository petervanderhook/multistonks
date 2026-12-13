param([switch]$Run)
$ErrorActionPreference='Stop'
$nativeRoot=Split-Path $PSScriptRoot -Parent
$buildRoot=Join-Path $nativeRoot 'build/owner-custody-release'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC/Auxiliary/Build/vcvars64.bat'
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$nativeRoot\vendor" /Fo"$buildRoot\\" "$PSScriptRoot\owner-custody-release.cpp" "$PSScriptRoot\owner-custody-release-check.cpp" "$PSScriptRoot\client-custody-protocol.cpp" "$nativeRoot\gameplay\action-json.cpp" "$nativeRoot\ledger\shared-stock-custody.cpp" /link /OUT:"$buildRoot\owner-custody-release-check.exe" bcrypt.lib user32.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Owner custody-release compilation failed'}
if($Run){& (Join-Path $buildRoot 'owner-custody-release-check.exe') (Join-Path $buildRoot ('case-'+[Guid]::NewGuid().ToString('N')));if($LASTEXITCODE -ne 0){throw 'Owner custody-release checks failed'}}
