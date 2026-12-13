param([string]$ToolchainRoot='', [switch]$Run)
$ErrorActionPreference='Stop'
if (!$ToolchainRoot) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft VisualStudio\Installer\vswhere.exe'
    if (!(Test-Path -LiteralPath $vswhere)) { $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe' }
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) { throw 'MSVC toolchain missing' }
$buildRoot=Join-Path $PSScriptRoot 'build\native-snapshot-stager'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /DSTONKS_NATIVE_SNAPSHOT_CHECK /Fo"$buildRoot\\" "$PSScriptRoot\host-opening.cpp" "$PSScriptRoot\host-opening-store.cpp" "$PSScriptRoot\native-save-checkpoint.cpp" "$PSScriptRoot\native-save-witness.cpp" "$PSScriptRoot\native-world-witness.cpp" "$PSScriptRoot\native-generation-store.cpp" "$PSScriptRoot\native-snapshot-stager.cpp" "$PSScriptRoot\native-snapshot-stager-check.cpp" /link /OUT:"$buildRoot\native-snapshot-stager-check.exe" bcrypt.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Native snapshot stager build failed' }
if ($Run) {
    $cases=Join-Path (Split-Path $PSScriptRoot -Parent) ('build\ns-'+[guid]::NewGuid().ToString('N').Substring(0,8))
    Write-Output "Synthetic snapshot cases: $cases"
    & (Join-Path $buildRoot 'native-snapshot-stager-check.exe') $cases
    if ($LASTEXITCODE -ne 0) { throw 'Native snapshot stager checks failed' }
}
