param([string]$ToolchainRoot='', [switch]$BuildOnly)
$ErrorActionPreference='Stop'
if (!$ToolchainRoot) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (!(Test-Path -LiteralPath $vswhere)) { throw 'MSVC discovery unavailable; pass -ToolchainRoot' }
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) { throw 'MSVC toolchain missing' }
$buildRoot=Join-Path $PSScriptRoot 'build\actor-state'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /Fo"$buildRoot\\" "$PSScriptRoot\host-opening.cpp" "$PSScriptRoot\host-opening-store.cpp" "$PSScriptRoot\actor-state.cpp" "$PSScriptRoot\actor-state-check.cpp" /link /OUT:"$buildRoot\actor-state-check.exe" bcrypt.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Actor-state identity build failed' }
if ($BuildOnly) { return }
# Keep native SQLite fixture filenames below Windows MAX_PATH. Production
# roots that exceed OS path limits fail closed with StorageFailure; shortening
# test roots must not hide codec, transaction or identity failures.
$caseParent=Join-Path $PSScriptRoot '..\build'
New-Item -ItemType Directory -Path $caseParent -Force | Out-Null
$runRoot=Join-Path ([IO.Path]::GetFullPath($caseParent)) ('ac-'+[Guid]::NewGuid().ToString('N').Substring(0,8))
& (Join-Path $buildRoot 'actor-state-check.exe') $runRoot
if ($LASTEXITCODE -ne 0) { throw 'Actor-state identity checks failed' }
