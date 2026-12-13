param([switch]$Run,[string]$FixtureRoot='')
$ErrorActionPreference='Stop'
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$buildRoot=Join-Path $PSScriptRoot 'build\host-day-journal'
$bridge=Split-Path $PSScriptRoot -Parent
$vendor=Join-Path $bridge 'vendor'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /Fo"$buildRoot\\" "$bridge\gameplay\native-client-world-codec.cpp" "$PSScriptRoot\native-company-day-inputs.cpp" "$PSScriptRoot\native-host-day-journal-check.cpp" "$vendor\YYToolkit\YYTK_Shared_Types.cpp" /link /OUT:"$buildRoot\native-host-day-journal-check.exe" user32.lib bcrypt.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw 'Native host-day journal build failed' }
if ($Run) {
 if ($FixtureRoot) { & (Join-Path $buildRoot 'native-host-day-journal-check.exe') $FixtureRoot }
 else { & (Join-Path $buildRoot 'native-host-day-journal-check.exe') }
 if ($LASTEXITCODE -ne 0) { throw 'Native host-day journal checks failed' }
}
