param(
    [string]$SdkRoot = (Join-Path $PSScriptRoot 'build\deps\sdk\YYToolkit-d5cc0078bfbfd5907884ad3fe0b3c6cbaa1c3f54'),
    [string]$ToolchainRoot = '',
    [switch]$CheckCompatibility,
    [switch]$Incremental,
    [string]$TlsSourceRoot = (Join-Path $PSScriptRoot 'build\deps\mbedtls-4.1.2'),
    [string]$TlsLibraryRoot = (Join-Path $PSScriptRoot 'build\deps\mbedtls-build'),
    [string]$SteamRoot = 'C:\Program Files (x86)\Steam\steamapps\common\STONKS-9800',
    [string]$GogRoot = 'C:\Program Files\GOG Galaxy\Games\STONKS-9800 Stock Market Simulator'
)
$ErrorActionPreference = 'Stop'
if (!$ToolchainRoot) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $ToolchainRoot = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    }
    if (!$ToolchainRoot) { throw 'Install the MSVC x64 C++ build tools or pass -ToolchainRoot.' }
}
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
cl.exe /nologo /MP4 /std:c++20 /EHsc /MD /O2 /DNDEBUG /DWIN32_LEAN_AND_MEAN /DNOMINMAX /LD /I"$vendorRoot" /I"$TlsSourceRoot\include" /I"$TlsSourceRoot\tf-psa-crypto\include" /I"$TlsSourceRoot\tf-psa-crypto\drivers\builtin\include" /Fo"$buildRoot\\" "$PSScriptRoot\src\bridge.cpp" "$PSScriptRoot\actor-context\native-global-average-probe.cpp" "$PSScriptRoot\actor-context\native-short-costs-probe.cpp" "$PSScriptRoot\actor-context\native-self-debt-probe.cpp" "$PSScriptRoot\actor-context\native-field-context.cpp" "$PSScriptRoot\actor-context\native-calendar-observer.cpp" "$PSScriptRoot\actor-context\native-actor-cell-frame.cpp" "$PSScriptRoot\actor-context\native-actor-cell-frame-data.cpp" "$PSScriptRoot\actor-context\native-day-context-frame.cpp" "$PSScriptRoot\actor-context\native-day-context-frame-data.cpp" "$PSScriptRoot\actor-context\native-context-resource-snapshot.cpp" "$PSScriptRoot\actor-context\native-current-resource-data.cpp" "$PSScriptRoot\actor-context\native-private-resources.cpp" "$PSScriptRoot\actor-context\native-private-resources-data.cpp" "$PSScriptRoot\actor-retirement\native-retirement.cpp" "$PSScriptRoot\actor-retirement\native-retirement-store.cpp" "$PSScriptRoot\actor-retirement\native-host-origin.cpp" "$PSScriptRoot\actor-retirement\native-host-origin-store.cpp" "$PSScriptRoot\src\native-session-bridge.cpp" "$PSScriptRoot\src\world-owner-process.cpp" "$PSScriptRoot\src\native-world-supervisor.cpp" "$PSScriptRoot\src\host-session-store.cpp" "$PSScriptRoot\src\player-connection-store.cpp" "$PSScriptRoot\src\native-client-permit.cpp" "$PSScriptRoot\actor-initialization\native-multiplayer-profile.cpp" "$PSScriptRoot\client-character\native-client-cash-grant.cpp" "$PSScriptRoot\client-character\native-cash-grant-client.cpp" "$PSScriptRoot\client-character\native-client-character.cpp" "$PSScriptRoot\client-character\native-client-rejoin.cpp" "$PSScriptRoot\client-character\native-client-rejoin-preflight.cpp" "$PSScriptRoot\client-character\native-client-trades.cpp" "$PSScriptRoot\client-character\stock-order-interruption.cpp" "$PSScriptRoot\client-character\native-client-properties.cpp" "$PSScriptRoot\client-character\native-client-trade-wallet.cpp" "$PSScriptRoot\client-character\native-wallet-epoch.cpp" "$PSScriptRoot\client-character\native-trade-journal.cpp" "$PSScriptRoot\client-character\client-custody-protocol.cpp" "$PSScriptRoot\client-character\owner-custody-release.cpp" "$PSScriptRoot\ledger\shared-stock-custody.cpp" "$PSScriptRoot\client-character\native-multiplayer-load-guard.cpp" "$PSScriptRoot\gameplay\native-client-world.cpp" "$PSScriptRoot\gameplay\native-property-catalog.cpp" "$PSScriptRoot\day-transition\native-guest-company-delete.cpp" "$PSScriptRoot\gameplay\native-client-world-codec.cpp" "$PSScriptRoot\gameplay\native-company-charts.cpp" "$PSScriptRoot\gameplay\private-corporate-action.cpp" "$PSScriptRoot\gameplay\company-charts-data.cpp" "$PSScriptRoot\transport\worker\session-worker.cpp" "$PSScriptRoot\ledger\receipt-store.cpp" "$PSScriptRoot\ledger\trade-domain.cpp" "$PSScriptRoot\actor-initialization\guest-creation.cpp" "$PSScriptRoot\actor-initialization\character-selection.cpp" "$PSScriptRoot\actor-initialization\character-catalog-protocol.cpp" "$PSScriptRoot\actor-initialization\native-character-catalog.cpp" "$PSScriptRoot\actor-initialization\native-perk-draft.cpp" "$PSScriptRoot\actor-initialization\character-opening.cpp" "$PSScriptRoot\actor-initialization\private-asset-opening.cpp" "$PSScriptRoot\actor-initialization\private-contacts-opening.cpp" "$PSScriptRoot\gameplay\action-json.cpp" "$PSScriptRoot\gameplay\native-market.cpp" "$PSScriptRoot\gameplay\native-onboarding-market.cpp" "$PSScriptRoot\gameplay\native-gameplay.cpp" "$PSScriptRoot\gameplay\native-host-stock-guard.cpp" "$PSScriptRoot\gameplay\native-stock-time.cpp" "$PSScriptRoot\gameplay\native-amy-time.cpp" "$PSScriptRoot\gameplay\ordinary-long-eligibility.cpp" "$PSScriptRoot\options\options-clock.cpp" "$PSScriptRoot\clock-rate\native-clock-rate.cpp" "$PSScriptRoot\clock-rate\calendar-soak.cpp" "$PSScriptRoot\day-transition\native-daily-stages.cpp" "$PSScriptRoot\day-transition\native-dim-policy.cpp" "$PSScriptRoot\day-transition\native-company-day-inputs.cpp" "$PSScriptRoot\day-transition\native-host-day-capture.cpp" "$PSScriptRoot\day-transition\native-host-day-journal.cpp" "$PSScriptRoot\day-transition\native-character-loan-day.cpp" "$PSScriptRoot\title-menu\native-title-menu.cpp" "$PSScriptRoot\title-menu\native-toolbar-command.cpp" "$PSScriptRoot\title-menu\host-creation.cpp" "$PSScriptRoot\title-menu\host-creation-hooks.cpp" "$PSScriptRoot\title-menu\host-creation-binding.cpp" "$PSScriptRoot\title-menu\creation-store.cpp" "$PSScriptRoot\topbar\native-topbar.cpp" "$PSScriptRoot\actor-guards\actor-guards.cpp" "$PSScriptRoot\quote-probe\native-quote-probe.cpp" "$PSScriptRoot\actor-initialization\actor-initialization.cpp" "$PSScriptRoot\actor-initialization\native-fresh-capture.cpp" "$PSScriptRoot\actor-initialization\native-host-opening.cpp" "$PSScriptRoot\actor-initialization\native-actor-base.cpp" "$PSScriptRoot\actor-initialization\native-actor-base-store.cpp" "$PSScriptRoot\actor-initialization\native-actor-base-decode.cpp" "$PSScriptRoot\actor-initialization\native-save-evidence.cpp" "$PSScriptRoot\actor-initialization\native-client-checkpoint.cpp" "$PSScriptRoot\actor-initialization\native-host-checkpoint.cpp" "$PSScriptRoot\actor-initialization\world-checkpoint-bundle.cpp" "$PSScriptRoot\actor-initialization\native-host-load.cpp" "$PSScriptRoot\actor-initialization\host-checkpoint-store.cpp" "$PSScriptRoot\actor-initialization\client-checkpoint-store.cpp" "$PSScriptRoot\actor-initialization\native-client-checkpoint-load.cpp" "$PSScriptRoot\actor-initialization\native-client-checkpoint-canonical.cpp" "$PSScriptRoot\actor-initialization\native-client-checkpoint-restored.cpp" "$PSScriptRoot\client-character\client-checkpoint-reconcile.cpp" "$PSScriptRoot\client-character\client-checkpoint-reconcile-history.cpp" "$PSScriptRoot\client-character\native-checkpoint-journals.cpp" "$PSScriptRoot\client-character\native-checkpoint-reconcile.cpp" "$PSScriptRoot\client-character\native-checkpoint-reconcile-session.cpp" "$PSScriptRoot\actor-initialization\native-save-checkpoint.cpp" "$PSScriptRoot\actor-initialization\native-save-witness.cpp" "$PSScriptRoot\actor-initialization\native-world-witness.cpp" "$PSScriptRoot\actor-initialization\native-generation-store.cpp" "$PSScriptRoot\actor-initialization\native-snapshot-stager.cpp" "$PSScriptRoot\actor-initialization\actor-state.cpp" "$PSScriptRoot\actor-initialization\host-opening.cpp" "$PSScriptRoot\actor-initialization\host-opening-store.cpp" "$PSScriptRoot\actor-initialization\opening-codec.cpp" "$PSScriptRoot\actor-initialization\starting-cash.cpp" "$vendorRoot\YYToolkit\YYTK_Shared_Types.cpp" /link /OUT:"$buildRoot\StonksMultiplayer.dll" /IMPLIB:"$buildRoot\StonksMultiplayer.lib" /PDB:"$buildRoot\StonksMultiplayer.pdb" "$TlsLibraryRoot\library\Release\mbedtls.lib" "$TlsLibraryRoot\library\Release\mbedx509.lib" "$TlsLibraryRoot\tf-psa-crypto\core\Release\tfpsacrypto.lib" bcrypt.lib user32.lib ws2_32.lib
exit /b %errorlevel%
"@
$batchPath = Join-Path $buildRoot 'compile.cmd'
if($Incremental){
    . (Join-Path $PSScriptRoot 'incremental-native-build.ps1')
    Invoke-IncrementalNativeBuild -Batch $batch -BuildRoot $buildRoot -FingerprintRoots @($PSScriptRoot,$TlsSourceRoot) | Out-Null
}else{
    [System.IO.File]::WriteAllText($batchPath, $batch, [System.Text.Encoding]::ASCII)
    & $env:ComSpec /d /c $batchPath
    if ($LASTEXITCODE -ne 0) { throw "Native bridge build failed ($LASTEXITCODE)." }
}
Get-Item -LiteralPath (Join-Path $buildRoot 'StonksMultiplayer.dll') | Select-Object Name,Length,LastWriteTime
if ($CheckCompatibility) {
    if(!(Test-Path -LiteralPath (Join-Path $PSScriptRoot 'src\check-compatibility.cpp'))){
        throw 'Optional compatibility diagnostics are local to the development checkout. Build without -CheckCompatibility.'
    }
    $testBatch = @"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /Fo"$buildRoot\\" "$PSScriptRoot\src\check-compatibility.cpp" /link /OUT:"$buildRoot\check-compatibility.exe"
exit /b %errorlevel%
"@
    $testBatchPath = Join-Path $buildRoot 'compile-check.cmd'
    [IO.File]::WriteAllText($testBatchPath, $testBatch, [Text.Encoding]::ASCII)
    & $env:ComSpec /d /c $testBatchPath
    if ($LASTEXITCODE -ne 0) { throw 'Native guard diagnostic build failed.' }
    & (Join-Path $buildRoot 'check-compatibility.exe') (Join-Path $buildRoot 'StonksMultiplayer.dll') (Join-Path $SteamRoot 'STONKS-9800.exe') (Join-Path $GogRoot 'STONKS-9800.exe') (Join-Path $buildRoot ('guard-fixtures-'+[Guid]::NewGuid().ToString('N')))
    if ($LASTEXITCODE -ne 0) { throw 'Native guard compatibility checks failed.' }
}
