param([string]$ToolchainRoot='')
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'incremental-native-build.ps1')
if (!$ToolchainRoot) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) {throw 'MSVC toolchain missing'}
$fixture=Join-Path $PSScriptRoot ('build\incremental-fixture-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $fixture -Force | Out-Null
$header=Join-Path $fixture 'shared.hpp';$unused=Join-Path $fixture 'unused.hpp'
$first=Join-Path $fixture 'first.cpp';$second=Join-Path $fixture 'second.cpp'
[IO.File]::WriteAllText($header,"#pragma once`n#define FIXTURE_VALUE 7`n")
[IO.File]::WriteAllText($unused,"#pragma once`n// header inventory fixture`n")
[IO.File]::WriteAllText($first,"#include `"shared.hpp`"`nextern int fixture_second();`nextern `"C`" __declspec(dllexport) int fixture_value(){return FIXTURE_VALUE+fixture_second();}`n")
$secondText='int fixture_second(){return 3;}'+"`n"
[IO.File]::WriteAllText($second,$secondText)
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /MP4 /std:c++20 /EHsc /MD /O2 /DNDEBUG /DNOMINMAX /LD /I"$fixture" /Fo"$fixture\\" "$first" "$second" /link /OUT:"$fixture\fixture.dll" /IMPLIB:"$fixture\fixture.lib" /PDB:"$fixture\fixture.pdb"
exit /b %errorlevel%
"@
$checks=0
function Assert-Fixture([bool]$Condition,[string]$Label) {
    if(!$Condition) {throw "Incremental fixture failed: $Label"}
    $script:checks++
}
function Build-Fixture([string]$Command=$batch) {
    Invoke-IncrementalNativeBuild -Batch $Command -BuildRoot $fixture -FingerprintRoots @($fixture)
}
$result=Build-Fixture
Assert-Fixture ($result.Compiled -eq 2 -and $result.Reused -eq 0) 'first compiles all'
Assert-Fixture (Test-Path -LiteralPath (Join-Path $fixture 'fixture.dll')) 'linked DLL exists'
$manifestHash=Get-NativeBuildHash $result.Manifest
$result=Build-Fixture
Assert-Fixture ($result.Compiled -eq 0 -and $result.Reused -eq 2) 'unchanged skips compilation'
Assert-Fixture ((Get-NativeBuildHash $result.Manifest) -eq $manifestHash) 'unchanged manifest stable'
[IO.File]::WriteAllText($second,'int fixture_second(){return 4;}'+"`n")
$result=Build-Fixture
Assert-Fixture ($result.Compiled -eq 1 -and $result.Reused -eq 1) 'one changed CPP compiles once'
[IO.File]::AppendAllText($unused,"// any header change invalidates all`n")
$result=Build-Fixture
Assert-Fixture ($result.Compiled -eq 0 -and $result.Reused -eq 2) 'unreferenced header change compiles zero'
[IO.File]::AppendAllText($header,"// actual dependency changed`n")
$result=Build-Fixture
Assert-Fixture ($result.Compiled -eq 1 -and $result.Reused -eq 1) 'only source with changed transitive header recompiles'
$object=Join-Path $fixture 'incremental-native\objects\first.obj'
[IO.File]::AppendAllText($object,'corruption fixture')
$result=Build-Fixture
Assert-Fixture ($result.Compiled -eq 1 -and $result.Reused -eq 1) 'uncertain object invalidates only its TU'
$depReport=Join-Path $fixture 'incremental-native\dependencies\first.json'
Move-Item -LiteralPath $depReport -Destination ($depReport+'.missing-fixture')
$result=Build-Fixture
Assert-Fixture ($result.Compiled -eq 1 -and $result.Reused -eq 1) 'missing compiler dependency metadata recompiles affected TU'
[IO.File]::WriteAllText($depReport,'{}')
$result=Build-Fixture
Assert-Fixture ($result.Compiled -eq 1 -and $result.Reused -eq 1) 'corrupt dependency metadata recompiles affected TU'
$manifestHash=Get-NativeBuildHash $result.Manifest
[IO.File]::WriteAllText($second,"#error deliberate fixture compilation failure`n")
$failed=$false
try {Build-Fixture | Out-Null} catch {$failed=$true}
Assert-Fixture $failed 'compile failure reported'
Assert-Fixture ((Get-NativeBuildHash $result.Manifest) -eq $manifestHash) 'failed build does not publish manifest'
[IO.File]::WriteAllText($second,'int fixture_second(){return 4;}'+"`n")
$result=Build-Fixture
Assert-Fixture ($result.Compiled -eq 0 -and $result.Reused -eq 2) 'failed staging cannot poison old objects'
$result=Build-Fixture ($batch.Replace('/O2','/Od'))
Assert-Fixture ($result.Compiled -eq 2) 'compiler option change invalidates all'
$result=Build-Fixture ($batch.Replace('/DNDEBUG /DNOMINMAX','/DNOMINMAX /DNDEBUG'))
Assert-Fixture ($result.Compiled -eq 2) 'reordered compiler options invalidate all'
$result=Build-Fixture
Assert-Fixture ($result.Compiled -eq 2) 'restored options create matching objects'
$manifest=Get-Content -LiteralPath $result.Manifest -Raw | ConvertFrom-Json -Depth 25
Assert-Fixture ($manifest.schema -eq 2) 'per-TU cache schema versioned'
Assert-Fixture (@($manifest.sources[0].dependencies).Count -eq 1 -and @($manifest.sources[1].dependencies).Count -eq 0) 'actual MSVC reports preserve per-source dependency sets'
$collision=Join-Path $fixture 'collision';New-Item -ItemType Directory -Path $collision -Force | Out-Null
$duplicate=Join-Path $collision 'first.cpp';[IO.File]::WriteAllText($duplicate,'int duplicate_fixture;')
$bad=$batch.Replace('"'+$second+'"','"'+$duplicate+'"')
$failed=$false;try {Build-Fixture $bad | Out-Null} catch {$failed=$_.Exception.Message -like '*basenames*'}
Assert-Fixture $failed 'colliding object basenames rejected'
Write-Host "Incremental native build checks PASS $checks (fixture sources only)"
