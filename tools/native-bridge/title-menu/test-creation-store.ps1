param([string]$ToolchainRoot='')
$ErrorActionPreference='Stop'
if (!$ToolchainRoot) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (!(Test-Path -LiteralPath $vswhere)) { throw 'MSVC discovery unavailable; pass -ToolchainRoot' }
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) { throw 'MSVC toolchain missing' }
$buildRoot=Join-Path $PSScriptRoot 'build\creation-store'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /Fo"$buildRoot\\" "$PSScriptRoot\creation-store.cpp" "$PSScriptRoot\creation-store-check.cpp" /link /OUT:"$buildRoot\creation-store-check.exe" bcrypt.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Creation-store build failed' }
$runRoot=Join-Path $buildRoot ('synthetic-'+[Guid]::NewGuid().ToString('N'))
& (Join-Path $buildRoot 'creation-store-check.exe') $runRoot
if ($LASTEXITCODE -ne 0) { throw 'Creation provenance checks failed' }
