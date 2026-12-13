param([string]$ToolchainRoot='', [switch]$Run)
$ErrorActionPreference='Stop'
if(!$ToolchainRoot){
 $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
 $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if(!(Test-Path -LiteralPath $vcvars)){throw 'MSVC toolchain missing'}
$buildRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'build\shared-stock-custody'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /Fo"$buildRoot\\" "$PSScriptRoot\shared-stock-custody.cpp" "$PSScriptRoot\shared-stock-custody-check.cpp" /link /OUT:"$buildRoot\shared-stock-custody-check.exe" bcrypt.lib
exit /b %errorlevel%
"@
$compile=Join-Path $buildRoot 'compile.cmd';[IO.File]::WriteAllText($compile,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $compile
if($LASTEXITCODE -ne 0){throw 'Shared stock custody compile failed'}
if($Run){
 $fresh=Join-Path $buildRoot ('cases-'+[guid]::NewGuid().ToString('N'))
 & (Join-Path $buildRoot 'shared-stock-custody-check.exe') $fresh
 if($LASTEXITCODE -ne 0){throw 'Shared stock custody checks failed'}
}
