param([string]$ToolchainRoot='', [switch]$Run)
$ErrorActionPreference='Stop'
if(!$ToolchainRoot){
 $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
 $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if(!(Test-Path -LiteralPath $vcvars)){throw 'MSVC toolchain missing'}
$buildRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'build\client-custody-protocol'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /Fo"$buildRoot\\" "$PSScriptRoot\client-custody-protocol.cpp" "$PSScriptRoot\client-custody-protocol-check.cpp" "$PSScriptRoot\..\gameplay\action-json.cpp" "$PSScriptRoot\..\ledger\shared-stock-custody.cpp" /link /OUT:"$buildRoot\client-custody-protocol-check.exe" bcrypt.lib
exit /b %errorlevel%
"@
$compile=Join-Path $buildRoot 'compile.cmd';[IO.File]::WriteAllText($compile,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $compile
if($LASTEXITCODE -ne 0){throw 'Client custody protocol compile failed'}
if($Run){
 $fresh=Join-Path $buildRoot ('cases-'+[guid]::NewGuid().ToString('N'))
 & (Join-Path $buildRoot 'client-custody-protocol-check.exe') $fresh
 if($LASTEXITCODE -ne 0){throw 'Client custody protocol checks failed'}
}
