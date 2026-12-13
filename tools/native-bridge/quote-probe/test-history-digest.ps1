param([string]$ToolchainRoot='')
$ErrorActionPreference='Stop'
if(!$ToolchainRoot){
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC/Auxiliary/Build/vcvars64.bat'
if(!(Test-Path -LiteralPath $vcvars)){throw 'Existing MSVC x64 toolchain required'}
$build=Join-Path (Split-Path $PSScriptRoot -Parent) 'build'
$command=Join-Path $build 'compile-history-digest.cmd'
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Fo"$build\history-digest-check.obj" "$PSScriptRoot\history-digest-check.cpp" /link /OUT:"$build\history-digest-check.exe" bcrypt.lib
exit /b %errorlevel%
"@
[IO.File]::WriteAllText($command,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $command
if($LASTEXITCODE){throw 'History digest checks failed to compile'}
& (Join-Path $build 'history-digest-check.exe')
if($LASTEXITCODE){throw 'History digest checks failed'}
