param([string]$ToolchainRoot='', [switch]$Run)
$ErrorActionPreference='Stop'
if (!$ToolchainRoot) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) { throw 'MSVC toolchain missing' }
$buildRoot=Join-Path $PSScriptRoot 'build\native-save-witness'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /DSTONKS_NATIVE_SAVE_WITNESS_CHECK /Fo"$buildRoot\\" "$PSScriptRoot\native-save-witness.cpp" "$PSScriptRoot\native-save-witness-check.cpp" /link /OUT:"$buildRoot\native-save-witness-check.exe"
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Native write witness build failed' }
if ($Run) {
    $cases=Join-Path (Split-Path $PSScriptRoot -Parent) ('build\sw-'+[guid]::NewGuid().ToString('N').Substring(0,8))
    & (Join-Path $buildRoot 'native-save-witness-check.exe') $cases
    if ($LASTEXITCODE -ne 0) { throw 'Native write witness checks failed' }
}
