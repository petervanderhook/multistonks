param(
    [string]$SdkRoot = (Join-Path $env:TEMP 'stonks-yytk-experimental\AurieFramework-YYToolkit-d5cc007'),
    [string]$ToolchainRoot = (Join-Path $env:TEMP 'stonks-msvc-buildtools'),
    [string]$TlsSourceRoot = (Join-Path $env:TEMP 'stonks-mbedtls-source\mbedtls-4.1.2'),
    [string]$TlsLibraryRoot = (Join-Path $env:TEMP 'stonks-mbedtls-build')
)
$ErrorActionPreference = 'Stop'
$vcvars = Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) { throw 'The MSVC C++ toolchain is not installed yet.' }
$vendorRoot = Join-Path $PSScriptRoot 'vendor'
foreach ($name in @('Aurie','FunctionWrapper','YYToolkit')) {
    New-Item -ItemType Directory -Path (Join-Path $vendorRoot $name) -Force | Out-Null
}
Copy-Item -LiteralPath (Join-Path $SdkRoot 'YYToolkit\include\Aurie\shared.hpp') -Destination (Join-Path $vendorRoot 'Aurie\shared.hpp') -Force
Copy-Item -LiteralPath (Join-Path $SdkRoot 'YYToolkit\include\FunctionWrapper\FunctionWrapper.hpp') -Destination (Join-Path $vendorRoot 'FunctionWrapper\FunctionWrapper.hpp') -Force
foreach ($file in Get-ChildItem -LiteralPath (Join-Path $SdkRoot 'YYToolkit\source\YYTK\Shared') -File) {
    Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $vendorRoot ('YYToolkit\' + $file.Name)) -Force
}
Copy-Item -LiteralPath (Join-Path $SdkRoot 'LICENSE') -Destination (Join-Path $vendorRoot 'YYToolkit-LICENSE') -Force
$buildRoot = Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
foreach ($inputFile in @((Join-Path $TlsSourceRoot 'include\mbedtls\ssl.h'), (Join-Path $TlsLibraryRoot 'library\Release\mbedtls.lib'))) {
    if (!(Test-Path -LiteralPath $inputFile)) { throw 'Stage verified Mbed TLS sources/libraries and specify their roots.' }
}
$batch = @"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /DNDEBUG /DWIN32_LEAN_AND_MEAN /DNOMINMAX /LD /I"$vendorRoot" /I"$TlsSourceRoot\include" /I"$TlsSourceRoot\tf-psa-crypto\include" /I"$TlsSourceRoot\tf-psa-crypto\drivers\builtin\include" /Fo"$buildRoot\\" "$PSScriptRoot\src\bridge.cpp" "$PSScriptRoot\src\native-session-bridge.cpp" "$PSScriptRoot\transport\worker\session-worker.cpp" "$PSScriptRoot\ledger\receipt-store.cpp" "$PSScriptRoot\options\options-clock.cpp" "$PSScriptRoot\clock-rate\native-clock-rate.cpp" "$PSScriptRoot\day-transition\native-daily-stages.cpp" "$PSScriptRoot\day-transition\native-dim-policy.cpp" "$PSScriptRoot\title-menu\native-title-menu.cpp" "$PSScriptRoot\topbar\native-topbar.cpp" "$PSScriptRoot\actor-guards\actor-guards.cpp" "$PSScriptRoot\quote-probe\native-quote-probe.cpp" "$PSScriptRoot\actor-initialization\actor-initialization.cpp" "$PSScriptRoot\actor-initialization\native-fresh-capture.cpp" "$PSScriptRoot\actor-initialization\opening-codec.cpp" "$vendorRoot\YYToolkit\YYTK_Shared_Types.cpp" /link /OUT:"$buildRoot\StonksMultiplayer.dll" /IMPLIB:"$buildRoot\StonksMultiplayer.lib" /PDB:"$buildRoot\StonksMultiplayer.pdb" "$TlsLibraryRoot\library\Release\mbedtls.lib" "$TlsLibraryRoot\library\Release\mbedx509.lib" "$TlsLibraryRoot\tf-psa-crypto\core\Release\tfpsacrypto.lib" bcrypt.lib user32.lib ws2_32.lib
exit /b %errorlevel%
"@
$batchPath = Join-Path $buildRoot 'compile.cmd'
[System.IO.File]::WriteAllText($batchPath, $batch, [System.Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw "Native bridge build failed ($LASTEXITCODE)." }
Get-Item -LiteralPath (Join-Path $buildRoot 'StonksMultiplayer.dll') | Select-Object Name,Length,LastWriteTime
