param([string]$ToolchainRoot='', [switch]$Run)
$ErrorActionPreference='Stop'
if (!$ToolchainRoot) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) { throw 'MSVC toolchain missing' }
$buildRoot=Join-Path $PSScriptRoot 'build\actor-base'
$vendor=Join-Path (Split-Path $PSScriptRoot -Parent) 'vendor'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /Fo"$buildRoot\\" "$PSScriptRoot\host-opening.cpp" "$PSScriptRoot\native-actor-base.cpp" "$PSScriptRoot\native-actor-base-decode.cpp" "$PSScriptRoot\native-actor-base-store.cpp" "$PSScriptRoot\native-actor-base-check.cpp" "$vendor\YYToolkit\YYTK_Shared_Types.cpp" /link /OUT:"$buildRoot\native-actor-base-check.exe" user32.lib bcrypt.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Native actor base build failed' }
if ($Run) {
    $caseRoot=Join-Path (Split-Path $PSScriptRoot -Parent) ('build\ab-'+[guid]::NewGuid().ToString('N').Substring(0,8))
    New-Item -ItemType Directory -Path $caseRoot | Out-Null
    & (Join-Path $buildRoot 'native-actor-base-check.exe') $caseRoot
    if ($LASTEXITCODE -ne 0) { throw 'Native actor base checks failed' }
}
