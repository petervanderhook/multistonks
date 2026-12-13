param([string]$ToolchainRoot='', [switch]$Run)
$ErrorActionPreference='Stop'
if (!$ToolchainRoot) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) { throw 'MSVC toolchain missing' }
$buildRoot=Join-Path $PSScriptRoot 'build\native-multiplayer-profile'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Fo"$buildRoot\\" "$PSScriptRoot\native-multiplayer-profile.cpp" "$PSScriptRoot\..\gameplay\action-json.cpp" "$PSScriptRoot\native-multiplayer-profile-check.cpp" /link /OUT:"$buildRoot\native-multiplayer-profile-check.exe" bcrypt.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Native MP profile build failed' }
if ($Run) {
    $caseRoot=Join-Path $buildRoot ('fixture-'+[guid]::NewGuid().ToString('N').Substring(0,8))
    $exe=Join-Path $buildRoot 'native-multiplayer-profile-check.exe'
    $sha=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()
    & $exe $caseRoot $sha
    if ($LASTEXITCODE -ne 0) { throw 'Native MP profile checks failed' }
}
