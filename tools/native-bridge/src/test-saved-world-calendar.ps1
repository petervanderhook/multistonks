param([string]$ToolchainRoot='')
$ErrorActionPreference='Stop'
if(!$ToolchainRoot){
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC/Auxiliary/Build/vcvars64.bat'
if(!(Test-Path -LiteralPath $vcvars)){throw 'Existing MSVC x64 toolchain required'}
$build=Join-Path (Split-Path $PSScriptRoot -Parent) 'build'
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /W4 /WX /Fo"$build\saved-world-calendar-check.obj" "$PSScriptRoot\saved-world-calendar-check.cpp" /link /OUT:"$build\saved-world-calendar-check.exe"
exit /b %errorlevel%
"@
$command=Join-Path $build 'compile-saved-world-calendar-check.cmd'
[IO.File]::WriteAllText($command,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $command
if($LASTEXITCODE){throw 'Saved world calendar check compilation failed'}
& (Join-Path $build 'saved-world-calendar-check.exe')
if($LASTEXITCODE){throw 'Saved world calendar checks failed'}
