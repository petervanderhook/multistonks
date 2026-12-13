param([switch]$Run)
$ErrorActionPreference='Stop'
$buildRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'build\cash-grant-client'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$vcvars='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
$vendor=Join-Path (Split-Path $PSScriptRoot -Parent) 'vendor'
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /I"$vendor" /Fo"$buildRoot\\" "$PSScriptRoot\native-cash-grant-client.cpp" "$PSScriptRoot\native-cash-grant-client-check.cpp" "$PSScriptRoot\native-client-cash-grant.cpp" "$PSScriptRoot\client-custody-protocol.cpp" "$PSScriptRoot\..\gameplay\action-json.cpp" "$PSScriptRoot\..\ledger\receipt-store.cpp" "$PSScriptRoot\..\ledger\trade-domain.cpp" "$PSScriptRoot\..\ledger\shared-stock-custody.cpp" "$PSScriptRoot\..\actor-initialization\starting-cash.cpp" /link /OUT:"$buildRoot\check.exe" bcrypt.lib
exit /b %errorlevel%
"@
$compile=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($compile,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $compile
if($LASTEXITCODE -ne 0){throw 'Cash client compile failed'}
if($Run){& (Join-Path $buildRoot 'check.exe') (Join-Path $buildRoot ('case-'+[guid]::NewGuid().ToString('N')));if($LASTEXITCODE -ne 0){throw 'Cash client checks failed'}}
