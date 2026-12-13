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
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /Fo"$buildRoot\\" "$PSScriptRoot\receipt-store.cpp" "$PSScriptRoot\..\actor-initialization\starting-cash.cpp" "$PSScriptRoot\receipt-store-check.cpp" /link /OUT:"$buildRoot\receipt-store-check.exe" bcrypt.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Action-store build failed' }
$runRoot=Join-Path $buildRoot ('test-'+[Guid]::NewGuid().ToString('N'))
$results=& (Join-Path $buildRoot 'receipt-store-check.exe') $runRoot 2>&1
$testCode=$LASTEXITCODE
$results
$report=[ordered]@{
    checkedUtc=[DateTime]::UtcNow.ToString('o')
    passed=($testCode -eq 0)
    scope='Durable state/receipt atomicity only; no native game transaction or complete-world crash recovery claim'
    runDirectory=$runRoot
    checks=@($results | ForEach-Object { "$_" })
}
[IO.File]::WriteAllText((Join-Path $PSScriptRoot 'test-results.json'),($report | ConvertTo-Json -Depth 4),[Text.UTF8Encoding]::new($false))
if ($testCode -ne 0) { throw 'Action-store verification failed' }
