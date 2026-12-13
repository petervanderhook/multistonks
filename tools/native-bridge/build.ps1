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
# List production sources explicitly so local diagnostics stay out of the DLL.
$sources = @(
    'src\bridge.cpp'
    'actor-context\native-field-context.cpp'
    'actor-context\native-calendar-observer.cpp'
    'actor-context\native-actor-cell-frame.cpp'
    'actor-context\native-actor-cell-frame-data.cpp'
    'actor-context\native-day-context-frame.cpp'
    'actor-context\native-day-context-frame-data.cpp'
    'actor-context\native-context-resource-snapshot.cpp'
    'actor-context\native-current-resource-data.cpp'
    'actor-context\native-private-resources.cpp'
    'actor-context\native-private-resources-data.cpp'
    'actor-retirement\native-retirement.cpp'
    'actor-retirement\native-retirement-store.cpp'
    'actor-retirement\native-host-origin.cpp'
    'actor-retirement\native-host-origin-store.cpp'
    'src\native-session-bridge.cpp'
    'src\world-owner-process.cpp'
    'src\native-world-supervisor.cpp'
    'src\host-session-store.cpp'
    'src\player-connection-store.cpp'
    'src\native-client-permit.cpp'
    'actor-initialization\native-multiplayer-profile.cpp'
    'client-character\native-client-cash-grant.cpp'
    'client-character\native-cash-grant-client.cpp'
    'client-character\native-client-character.cpp'
    'client-character\native-client-rejoin.cpp'
    'client-character\native-client-rejoin-preflight.cpp'
    'client-character\native-client-trades.cpp'
    'client-character\stock-order-interruption.cpp'
    'client-character\native-client-properties.cpp'
    'client-character\native-client-trade-wallet.cpp'
    'client-character\native-wallet-epoch.cpp'
    'client-character\native-trade-journal.cpp'
    'client-character\client-custody-protocol.cpp'
    'client-character\owner-custody-release.cpp'
    'ledger\shared-stock-custody.cpp'
    'client-character\native-multiplayer-load-guard.cpp'
    'gameplay\native-client-world.cpp'
    'gameplay\native-property-catalog.cpp'
    'day-transition\native-guest-company-delete.cpp'
    'gameplay\native-client-world-codec.cpp'
    'gameplay\native-company-charts.cpp'
    'gameplay\private-corporate-action.cpp'
    'gameplay\company-charts-data.cpp'
    'transport\worker\session-worker.cpp'
    'ledger\receipt-store.cpp'
    'ledger\trade-domain.cpp'
    'actor-initialization\guest-creation.cpp'
    'actor-initialization\character-selection.cpp'
    'actor-initialization\character-catalog-protocol.cpp'
    'actor-initialization\native-character-catalog.cpp'
    'actor-initialization\native-perk-draft.cpp'
    'actor-initialization\character-opening.cpp'
    'actor-initialization\private-asset-opening.cpp'
    'actor-initialization\private-contacts-opening.cpp'
    'gameplay\action-json.cpp'
    'gameplay\native-market.cpp'
    'gameplay\native-onboarding-market.cpp'
    'gameplay\native-gameplay.cpp'
    'gameplay\native-host-stock-guard.cpp'
    'gameplay\native-stock-time.cpp'
    'gameplay\native-amy-time.cpp'
    'gameplay\ordinary-long-eligibility.cpp'
    'options\options-clock.cpp'
    'clock-rate\native-clock-rate.cpp'
    'day-transition\native-daily-stages.cpp'
    'day-transition\native-dim-policy.cpp'
    'day-transition\native-company-day-inputs.cpp'
    'day-transition\native-host-day-capture.cpp'
    'day-transition\native-host-day-journal.cpp'
    'day-transition\native-character-loan-day.cpp'
    'title-menu\native-title-menu.cpp'
    'title-menu\native-toolbar-command.cpp'
    'title-menu\host-creation.cpp'
    'title-menu\host-creation-hooks.cpp'
    'title-menu\host-creation-binding.cpp'
    'title-menu\creation-store.cpp'
    'topbar\native-topbar.cpp'
    'actor-guards\actor-guards.cpp'
    'quote-probe\native-quote-probe.cpp'
    'actor-initialization\actor-initialization.cpp'
    'actor-initialization\native-fresh-capture.cpp'
    'actor-initialization\native-host-opening.cpp'
    'actor-initialization\native-actor-base.cpp'
    'actor-initialization\native-actor-base-store.cpp'
    'actor-initialization\native-actor-base-decode.cpp'
    'actor-initialization\native-save-evidence.cpp'
    'actor-initialization\native-client-checkpoint.cpp'
    'actor-initialization\native-host-checkpoint.cpp'
    'actor-initialization\world-checkpoint-bundle.cpp'
    'actor-initialization\native-host-load.cpp'
    'actor-initialization\host-checkpoint-store.cpp'
    'actor-initialization\client-checkpoint-store.cpp'
    'actor-initialization\native-client-checkpoint-load.cpp'
    'actor-initialization\native-client-checkpoint-canonical.cpp'
    'actor-initialization\native-client-checkpoint-restored.cpp'
    'client-character\client-checkpoint-reconcile.cpp'
    'client-character\client-checkpoint-reconcile-history.cpp'
    'client-character\native-checkpoint-journals.cpp'
    'client-character\native-checkpoint-reconcile.cpp'
    'client-character\native-checkpoint-reconcile-session.cpp'
    'actor-initialization\native-save-checkpoint.cpp'
    'actor-initialization\native-save-witness.cpp'
    'actor-initialization\native-world-witness.cpp'
    'actor-initialization\native-generation-store.cpp'
    'actor-initialization\native-snapshot-stager.cpp'
    'actor-initialization\actor-state.cpp'
    'actor-initialization\host-opening.cpp'
    'actor-initialization\host-opening-store.cpp'
    'actor-initialization\opening-codec.cpp'
    'actor-initialization\starting-cash.cpp'
    'vendor\YYToolkit\YYTK_Shared_Types.cpp'
) | ForEach-Object { Join-Path $PSScriptRoot $_ }

$flags = @(
    '/nologo', '/MP4', '/std:c++20', '/EHsc', '/MD', '/O2', '/DNDEBUG'
    '/DWIN32_LEAN_AND_MEAN', '/DNOMINMAX', '/LD'
    "/I$vendorRoot"
    "/I$TlsSourceRoot\include"
    "/I$TlsSourceRoot\tf-psa-crypto\include"
    "/I$TlsSourceRoot\tf-psa-crypto\drivers\builtin\include"
)
$linkArguments = @(
    "/OUT:$buildRoot\StonksMultiplayer.dll"
    "/IMPLIB:$buildRoot\StonksMultiplayer.lib"
    "/PDB:$buildRoot\StonksMultiplayer.pdb"
    "$TlsLibraryRoot\library\Release\mbedtls.lib"
    "$TlsLibraryRoot\library\Release\mbedx509.lib"
    "$TlsLibraryRoot\tf-psa-crypto\core\Release\tfpsacrypto.lib"
    'bcrypt.lib', 'user32.lib', 'ws2_32.lib'
)

# A response file keeps long checkout paths and source lists within cmd.exe limits.
function Invoke-NativeCompiler([string]$Path, [string]$Prefix, [string[]]$Arguments) {
    $response = [IO.Path]::ChangeExtension($Path, 'rsp')
    $quoted = foreach ($token in $Arguments) {
        if ($token -match '["\r\n]') { throw 'Invalid compiler argument.' }
        # Double trailing backslashes before the closing quote, including /Fo paths.
        '"' + ($token -replace '(\\+)$', '$1$1') + '"'
    }
    # MSVC only forwards arguments on the same line as /link to the linker.
    [IO.File]::WriteAllText($response, ($quoted -join ' '), [Text.Encoding]::Unicode)
    $batch = $Prefix + @"
cl.exe @"$response"
exit /b %errorlevel%
"@
    [IO.File]::WriteAllText($Path, $batch, [Text.Encoding]::ASCII)
    & $env:ComSpec /d /c $Path
    if ($LASTEXITCODE -ne 0) { throw "Native build failed in $Path ($LASTEXITCODE)." }
}

$prefix = @"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%

"@
if ($Incremental) {
    . (Join-Path $PSScriptRoot 'incremental-native-build.ps1')
    Invoke-IncrementalNativeBuild -Prefix $prefix -Flags $flags -Sources $sources -LinkArguments $linkArguments `
        -BuildRoot $buildRoot -FingerprintRoots @($PSScriptRoot,$TlsSourceRoot) | Out-Null
} else {
    $arguments = $flags + "/Fo$buildRoot\" + $sources + '/link' + $linkArguments
    Invoke-NativeCompiler (Join-Path $buildRoot 'compile.cmd') $prefix $arguments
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
