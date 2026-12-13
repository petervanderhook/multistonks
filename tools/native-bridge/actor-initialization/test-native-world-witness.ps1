param([string]$ToolchainRoot='', [switch]$Run)
$ErrorActionPreference='Stop'
if (!$ToolchainRoot) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) { throw 'MSVC toolchain missing' }
$buildRoot=Join-Path $PSScriptRoot 'build\native-world-witness'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /DSTONKS_NATIVE_SAVE_WITNESS_CHECK /Fo"$buildRoot\\" "$PSScriptRoot\native-save-witness.cpp" "$PSScriptRoot\native-save-checkpoint.cpp" "$PSScriptRoot\native-world-witness.cpp" "$PSScriptRoot\native-world-witness-check.cpp" /link /OUT:"$buildRoot\native-world-witness-check.exe"
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Native world witness build failed' }
if ($Run) {
    $cases=Join-Path (Split-Path $PSScriptRoot -Parent) ('build\ww-'+[guid]::NewGuid().ToString('N').Substring(0,8))
    & (Join-Path $buildRoot 'native-world-witness-check.exe') $cases
    if ($LASTEXITCODE -ne 0) { throw 'Native world witness checks failed' }
}
