param([string]$ToolchainRoot='')
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'incremental-native-build.ps1')
if(!$ToolchainRoot){$where=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe';$ToolchainRoot=& $where -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
$root=Join-Path $PSScriptRoot ('build\dependency-cases-'+[guid]::NewGuid().ToString('N'));[void][IO.Directory]::CreateDirectory($root)
$inner=Join-Path $root 'inner.hpp';$outer=Join-Path $root 'outer.hpp';$first=Join-Path $root 'first.cpp';$second=Join-Path $root 'second.cpp';$third=Join-Path $root 'third.cpp'
[IO.File]::WriteAllText($inner,"#pragma once`n#define VALUE 7`n")
[IO.File]::WriteAllText($outer,"#pragma once`n#include `"inner.hpp`"`n")
[IO.File]::WriteAllText($first,"#include `"outer.hpp`"`nextern int second();`nextern `"C`" __declspec(dllexport) int value(){return VALUE+second();}`n")
[IO.File]::WriteAllText($second,'int second(){return 1;}')
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /MP2 /std:c++20 /EHsc /MD /O2 /LD /I"$root" /Fo"$root\\" "$first" "$second" /link /OUT:"$root\fixture.dll" /IMPLIB:"$root\fixture.lib"
exit /b %errorlevel%
"@
$checks=0
function Assert-Case([bool]$Ok,[string]$Label){if(!$Ok){throw "Dependency fixture failed: $Label"};$script:checks++}
function Build-Case([string]$Command=$batch){Invoke-IncrementalNativeBuild -Batch $Command -BuildRoot $root -FingerprintRoots @($root)}
$result=Build-Case;Assert-Case ($result.Compiled -eq 2) 'initial two TUs'
$result=Build-Case;Assert-Case ($result.Compiled -eq 0) 'unchanged zero'
[IO.File]::AppendAllText($inner,"`n// transitive-only change`n")
$result=Build-Case;Assert-Case ($result.Compiled -eq 1 -and $result.Reused -eq 1) 'nested dependency only affected TU'
$manifest=Get-Content -LiteralPath $result.Manifest -Raw | ConvertFrom-Json -Depth 25
Assert-Case (@($manifest.sources[0].dependencies).Count -eq 2) 'compiler records both direct and transitive includes'
[IO.File]::WriteAllText((Join-Path $root 'unlinked-prototype.hpp'),'struct UnlinkedPrototype {};')
$result=Build-Case;Assert-Case ($result.Compiled -eq 0 -and $result.Reused -eq 2) 'new unrelated prototype header causes zero compilation'
[IO.File]::WriteAllText($third,'int third(){return 3;}')
$three=$batch.Replace('"'+$second+'"','"'+$second+'" "'+$third+'"')
$result=Build-Case $three;Assert-Case ($result.Compiled -eq 1 -and $result.Reused -eq 2) 'added source compiles only new TU'
$result=Build-Case;Assert-Case ($result.Compiled -eq 0 -and $result.Reused -eq 2) 'removed source uses only current two objects'
$manifest=Get-Content -LiteralPath $result.Manifest -Raw | ConvertFrom-Json -Depth 25
Assert-Case (@($manifest.sources).Count -eq 2) 'current source manifest excludes removed TU'
# Match report hash deliberately so actual metadata validation, not just its
# outer hash, must reject the wrong compiler-reported source.
$report=$manifest.sources[0].report;$data=Get-Content -LiteralPath $report -Raw | ConvertFrom-Json -Depth 30;$data.Data.Source=$second
[IO.File]::WriteAllText($report,($data | ConvertTo-Json -Depth 30),[Text.Encoding]::UTF8)
$manifest.sources[0].reportHash=Get-NativeBuildHash $report
[IO.File]::WriteAllText($result.Manifest,($manifest | ConvertTo-Json -Depth 25),[Text.Encoding]::UTF8)
$result=Build-Case;Assert-Case ($result.Compiled -eq 1 -and $result.Reused -eq 1) 'wrong-source dependency report never reuses its object'
$before=Get-NativeBuildHash $result.Manifest;$dll=Get-NativeBuildHash (Join-Path $root 'fixture.dll')
Move-Item -LiteralPath $inner -Destination ($inner+'.fixture-backup')
$failed=$false;try{Build-Case | Out-Null}catch{$failed=$true}
Assert-Case $failed 'missing dependency never reuses stale object'
Assert-Case ((Get-NativeBuildHash $result.Manifest) -eq $before -and (Get-NativeBuildHash (Join-Path $root 'fixture.dll')) -eq $dll) 'failed dependency scan preserves committed manifest and DLL'
Move-Item -LiteralPath ($inner+'.fixture-backup') -Destination $inner
$result=Build-Case;Assert-Case ($result.Compiled -eq 0 -and $result.Reused -eq 2) 'restored identical dependency uses last good cache'
Write-Host "Incremental transitive dependency checks PASS $checks (isolated compiler fixture only)"
