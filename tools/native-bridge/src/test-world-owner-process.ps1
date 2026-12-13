param([string]$ToolchainRoot='C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools')
$ErrorActionPreference='Stop'
$bridge=Split-Path $PSScriptRoot -Parent
$build=Join-Path $bridge 'build/owner-process-check'
New-Item -ItemType Directory -Path $build -Force | Out-Null
$vcvars=Join-Path $ToolchainRoot 'VC/Auxiliary/Build/vcvars64.bat'
$vendor=Join-Path $bridge 'vendor'
$tls=Join-Path $bridge 'build/deps/mbedtls-4.1.2'
$libraries=Join-Path $bridge 'build/deps/mbedtls-build'
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /Gy /DNOMINMAX /I"$vendor" /I"$tls\include" /I"$tls\tf-psa-crypto\include" /I"$tls\tf-psa-crypto\drivers\builtin\include" /Fo"$build\\" "$bridge\actor-initialization\native-host-checkpoint.cpp" "$bridge\actor-initialization\host-checkpoint-store.cpp" "$bridge\src\host-session-store.cpp" "$bridge\transport\worker\session-worker.cpp" "$bridge\actor-initialization\world-checkpoint-bundle.cpp" "$bridge\ledger\shared-stock-custody.cpp" "$PSScriptRoot\world-owner-process.cpp" "$PSScriptRoot\world-owner-process-check.cpp" "$bridge\gameplay\action-json.cpp" "$bridge\actor-initialization\native-client-checkpoint.cpp" "$bridge\actor-initialization\native-save-witness.cpp" "$bridge\actor-initialization\native-save-checkpoint.cpp" "$bridge\client-character\native-wallet-epoch.cpp" "$bridge\client-character\native-trade-journal.cpp" "$bridge\client-character\native-client-rejoin-preflight.cpp" "$bridge\gameplay\native-client-world-codec.cpp" /link /OPT:REF /OUT:"$build\world-owner-process-check.exe" "$libraries\library\Release\mbedtls.lib" "$libraries\library\Release\mbedx509.lib" "$libraries\tf-psa-crypto\core\Release\tfpsacrypto.lib" bcrypt.lib user32.lib crypt32.lib advapi32.lib ws2_32.lib
exit /b %errorlevel%
"@
$file=Join-Path $build 'compile-world-owner-process-check.cmd'
[IO.File]::WriteAllText($file,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $file
if($LASTEXITCODE -ne 0){throw 'Local owner process check failed to build.'}
& (Join-Path $build 'world-owner-process-check.exe') (Join-Path $build ('owner-check-'+[Guid]::NewGuid().ToString('N').Substring(0,8)))
if($LASTEXITCODE -ne 0){throw 'Local owner process check failed.'}
