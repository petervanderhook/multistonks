param([string]$ToolchainRoot='', [switch]$RunModel, [string]$FixtureRoot='')
$ErrorActionPreference='Stop'
if (!$ToolchainRoot) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) { throw 'MSVC toolchain missing' }
$buildRoot=Join-Path $PSScriptRoot 'build\guest-creation'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /Fo"$buildRoot\\" "$PSScriptRoot\guest-creation.cpp" "$PSScriptRoot\guest-creation-check.cpp" "$PSScriptRoot\starting-cash.cpp" "$PSScriptRoot\..\ledger\receipt-store.cpp" "$PSScriptRoot\..\ledger\trade-domain.cpp" /link /OUT:"$buildRoot\guest-creation-check.exe" bcrypt.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Guest creation build failed' }
if ($FixtureRoot) {
    & (Join-Path $buildRoot 'guest-creation-check.exe') $FixtureRoot
    if ($LASTEXITCODE -ne 0) { throw 'Guest creation storage checks failed' }
} elseif ($RunModel) {
    & (Join-Path $buildRoot 'guest-creation-check.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Guest creation model checks failed' }
}
