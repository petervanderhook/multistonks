param([string]$ToolchainRoot=(Join-Path $env:TEMP 'stonks-msvc-buildtools'))
$ErrorActionPreference='Stop'
$buildRoot=Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) { throw 'MSVC toolchain missing' }
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /Fo"$buildRoot\\" "$PSScriptRoot\starting-cash.cpp" "$PSScriptRoot\..\ledger\receipt-store.cpp" "$PSScriptRoot\..\ledger\trade-domain.cpp" "$PSScriptRoot\onboarding-check.cpp" /link /OUT:"$buildRoot\onboarding-check.exe" bcrypt.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile-onboarding.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Onboarding build failed' }
$runRoot=Join-Path $buildRoot ('onboarding-'+[Guid]::NewGuid().ToString('N'))
$results=& (Join-Path $buildRoot 'onboarding-check.exe') $runRoot 2>&1
$testCode=$LASTEXITCODE
$results
$report=[ordered]@{ checkedUtc=[DateTime]::UtcNow.ToString('o'); passed=($testCode -eq 0); scope='Exact native-currency price-ratio policy and durable per-character grants/retirement/receipts. Synthetic host data; no native world creation, estate parity or playable-finance claim'; runDirectory=$runRoot; checks=@($results | ForEach-Object { "$_" }) }
[IO.File]::WriteAllText((Join-Path $PSScriptRoot 'onboarding-results.json'),($report | ConvertTo-Json -Depth 4),[Text.UTF8Encoding]::new($false))
if ($testCode -ne 0) { throw 'Onboarding verification failed' }
