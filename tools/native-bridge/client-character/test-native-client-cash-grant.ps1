param([string]$ToolchainRoot='', [switch]$Run)
$ErrorActionPreference='Stop'
if(!$ToolchainRoot){
 $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
 $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if(!(Test-Path -LiteralPath $vcvars)){throw 'MSVC toolchain missing'}
$buildRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'build\native-cash-grant'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
& node (Join-Path $PSScriptRoot 'check-native-cash-wiring.cjs')
if($LASTEXITCODE -ne 0){throw 'Cash grant source fixture generation failed'}
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /Fo"$buildRoot\\" "$PSScriptRoot\native-client-cash-grant.cpp" "$PSScriptRoot\native-client-cash-grant-check.cpp" "$PSScriptRoot\..\gameplay\action-json.cpp" "$PSScriptRoot\..\ledger\receipt-store.cpp" "$PSScriptRoot\..\ledger\trade-domain.cpp" "$PSScriptRoot\..\ledger\shared-stock-custody.cpp" "$PSScriptRoot\..\actor-initialization\starting-cash.cpp" /link /OUT:"$buildRoot\native-client-cash-grant-check.exe" bcrypt.lib
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /Fo"$buildRoot\\" "$buildRoot\cash-wiring-check.cpp" "$PSScriptRoot\..\src\native-client-permit.cpp" "$PSScriptRoot\..\ledger\shared-stock-custody.cpp" "$buildRoot\native-client-cash-grant.obj" "$buildRoot\action-json.obj" "$buildRoot\receipt-store.obj" "$buildRoot\trade-domain.obj" "$buildRoot\starting-cash.obj" /link /OUT:"$buildRoot\cash-wiring-check.exe" bcrypt.lib
exit /b %errorlevel%
"@
$compile=Join-Path $buildRoot 'compile-check.cmd';[IO.File]::WriteAllText($compile,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $compile
if($LASTEXITCODE -ne 0){throw 'Cash grant compile failed'}
if($Run){
 & (Join-Path $buildRoot 'native-client-cash-grant-check.exe') (Join-Path $buildRoot ('cases-'+[guid]::NewGuid().ToString('N')))
 if($LASTEXITCODE -ne 0){throw 'Native cash grant checks failed'}
 & (Join-Path $buildRoot 'cash-wiring-check.exe') (Join-Path $buildRoot ('wiring-'+[guid]::NewGuid().ToString('N')))
 if($LASTEXITCODE -ne 0){throw 'Actual-source cash wiring checks failed'}
}
