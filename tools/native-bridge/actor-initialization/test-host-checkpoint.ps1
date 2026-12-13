param([switch]$Run)
$ErrorActionPreference='Stop'
$bridge=Split-Path $PSScriptRoot -Parent
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$buildRoot=Join-Path $bridge 'build\host-checkpoint-check'
$vendor=Join-Path $bridge 'vendor'
$tls=Join-Path $bridge 'build/deps/mbedtls-4.1.2'
$libraries=Join-Path $bridge 'build/deps/mbedtls-build'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /Gy /W4 /WX /DNOMINMAX /I"$vendor" /I"$tls\include" /I"$tls\tf-psa-crypto\include" /I"$tls\tf-psa-crypto\drivers\builtin\include" /Fo"$buildRoot\\" "$PSScriptRoot\native-host-checkpoint.cpp" "$PSScriptRoot\host-checkpoint-store.cpp" "$bridge\src\host-session-store.cpp" "$bridge\transport\worker\session-worker.cpp" "$PSScriptRoot\world-checkpoint-bundle.cpp" "$bridge\ledger\shared-stock-custody.cpp" "$PSScriptRoot\host-checkpoint-check.cpp" "$PSScriptRoot\native-client-checkpoint.cpp" "$PSScriptRoot\native-save-witness.cpp" "$PSScriptRoot\native-save-checkpoint.cpp" "$bridge\client-character\native-wallet-epoch.cpp" "$bridge\client-character\native-trade-journal.cpp" "$bridge\client-character\native-client-rejoin-preflight.cpp" "$bridge\gameplay\native-client-world-codec.cpp" /link /OPT:REF /OUT:"$buildRoot\host-checkpoint-check.exe" "$libraries\library\Release\mbedtls.lib" "$libraries\library\Release\mbedx509.lib" "$libraries\tf-psa-crypto\core\Release\tfpsacrypto.lib" bcrypt.lib user32.lib crypt32.lib advapi32.lib ws2_32.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Host checkpoint build failed' }
if ($Run) {
    & (Join-Path $buildRoot 'host-checkpoint-check.exe') (Join-Path $buildRoot ('fixture-'+[Guid]::NewGuid().ToString('N')))
    if ($LASTEXITCODE -ne 0) { throw 'Host checkpoint checks failed' }
}
