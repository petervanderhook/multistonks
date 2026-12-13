param([string]$ToolchainRoot='', [switch]$Run)
$ErrorActionPreference='Stop'
$bridgeRoot=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (!$ToolchainRoot) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) { throw 'MSVC toolchain missing' }
$tls=Join-Path $bridgeRoot 'build\deps\mbedtls-4.1.2'
$libraries=Join-Path $bridgeRoot 'build\deps\mbedtls-build'
$buildRoot=Join-Path $bridgeRoot 'build\join-routing-check'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
& node (Join-Path $PSScriptRoot 'generate-join-bridge-check.cjs')
if ($LASTEXITCODE -ne 0) { throw 'Join bridge fixture generation failed' }
& node (Join-Path $PSScriptRoot 'generate-native-action-check.cjs')
if ($LASTEXITCODE -ne 0) { throw 'Native action fixture generation failed' }
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /DNOMINMAX /I"$tls\include" /I"$tls\tf-psa-crypto\include" /I"$tls\tf-psa-crypto\drivers\builtin\include" /Fo"$buildRoot\\" "$PSScriptRoot\join-routing-check.cpp" /link /OUT:"$buildRoot\join-routing-check.exe" "$libraries\library\Release\mbedtls.lib" "$libraries\library\Release\mbedx509.lib" "$libraries\tf-psa-crypto\core\Release\tfpsacrypto.lib" bcrypt.lib ws2_32.lib
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /I"$bridgeRoot\src" /I"$PSScriptRoot" /Fo"$buildRoot\\" "$buildRoot\join-bridge-check.cpp" /link /OUT:"$buildRoot\join-bridge-check.exe"
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /I"$bridgeRoot\src" /I"$PSScriptRoot" /Fo"$buildRoot\\" "$buildRoot\native-action-check.cpp" "$bridgeRoot\src\native-client-permit.cpp" "$bridgeRoot\src\player-connection-store.cpp" "$bridgeRoot\gameplay\action-json.cpp" /link /OUT:"$buildRoot\native-action-check.exe"
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Join routing test build failed' }
if ($Run) {
    & (Join-Path $buildRoot 'join-routing-check.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Join routing tests failed' }
    & (Join-Path $buildRoot 'join-bridge-check.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Join bridge tests failed' }
    & (Join-Path $buildRoot 'native-action-check.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Native action bridge tests failed' }
}
