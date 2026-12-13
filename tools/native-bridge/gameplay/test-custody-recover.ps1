param([switch]$Run)
$ErrorActionPreference='Stop'
& node (Join-Path $PSScriptRoot 'check-custody-recover-source.cjs')
if($LASTEXITCODE -ne 0){throw 'Actual recovery source extraction failed'}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$base=Split-Path $PSScriptRoot -Parent
$buildRoot=Join-Path $base 'build\custody-recover'
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /Fo"$buildRoot\\" "$PSScriptRoot\custody-recover-check.cpp" "$base\ledger\shared-stock-custody.cpp" "$PSScriptRoot\action-json.cpp" "$base\client-character\client-custody-protocol.cpp" /link /OUT:"$buildRoot\custody-recover-check.exe" bcrypt.lib
exit /b %errorlevel%
"@
$command=Join-Path $buildRoot 'check.cmd';[IO.File]::WriteAllText($command,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $command
if($LASTEXITCODE -ne 0){throw 'Actual recovery compile failed'}
if($Run){& (Join-Path $buildRoot 'custody-recover-check.exe') (Join-Path $buildRoot ('cases-'+[guid]::NewGuid().ToString('N')));if($LASTEXITCODE -ne 0){throw 'Actual recovery fixture failed'}}
