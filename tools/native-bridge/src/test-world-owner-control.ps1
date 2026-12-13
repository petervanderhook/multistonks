param([string]$ToolchainRoot='')
$ErrorActionPreference='Stop'
if(!$ToolchainRoot){
 $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
 $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC/Auxiliary/Build/vcvars64.bat'
if(!(Test-Path -LiteralPath $vcvars)){throw 'Existing MSVC x64 toolchain required'}
$bridge=Split-Path $PSScriptRoot -Parent
$guardRoot=Join-Path $bridge ('build/owner-control-guards-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $guardRoot | Out-Null
$command=Join-Path $guardRoot 'compile.cmd'
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /W4 /WX /Fo"$guardRoot\\" "$PSScriptRoot\world-owner-control-check.cpp" "$bridge\gameplay\action-json.cpp" /link /OUT:"$guardRoot\check.exe"
exit /b %errorlevel%
"@
[IO.File]::WriteAllText($command,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $command
if($LASTEXITCODE){throw 'Owner control guard compilation failed'}
& (Join-Path $guardRoot 'check.exe')
if($LASTEXITCODE){throw 'Owner control guard checks failed'}
