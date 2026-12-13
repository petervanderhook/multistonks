param([string]$ToolchainRoot='', [switch]$Run)
$ErrorActionPreference='Stop'
$bridgeRoot=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (!$ToolchainRoot) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
$tls=Join-Path $bridgeRoot 'build\deps\mbedtls-4.1.2'
$libraries=Join-Path $bridgeRoot 'build\deps\mbedtls-build'
$buildRoot=Join-Path $bridgeRoot 'build\listen-scope-check'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /I"$tls\include" /I"$tls\tf-psa-crypto\include" /I"$tls\tf-psa-crypto\drivers\builtin\include" /Fo"$buildRoot\\" "$PSScriptRoot\session-worker.cpp" "$PSScriptRoot\listen-scope-check.cpp" /link /OUT:"$buildRoot\listen-scope-check.exe" "$libraries\library\Release\mbedtls.lib" "$libraries\library\Release\mbedx509.lib" "$libraries\tf-psa-crypto\core\Release\tfpsacrypto.lib" bcrypt.lib ws2_32.lib iphlpapi.lib
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /c /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridgeRoot\vendor" /Fo"$buildRoot\native-session-bridge.obj" "$bridgeRoot\src\native-session-bridge.cpp"
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Listen scope test build failed' }
if ($Run) {
    & (Join-Path $buildRoot 'listen-scope-check.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Listen scope checks failed' }
}
