param([switch]$Run)
$ErrorActionPreference='Stop'
& node (Join-Path $PSScriptRoot 'check-native-retained-events.cjs')
if($LASTEXITCODE -ne 0){throw 'Paired retained native event source guards failed'}
& node (Join-Path $PSScriptRoot 'check-retained-birth-source.cjs')
if($LASTEXITCODE -ne 0){throw 'Paired multiplayer birth calendar source guards failed'}
& node (Join-Path $PSScriptRoot 'check-native-full-create.cjs')
if($LASTEXITCODE -ne 0){throw 'Paired full constructor/menu source guards failed'}
& node (Join-Path $PSScriptRoot 'check-native-global-binding.cjs')
if($LASTEXITCODE -ne 0){throw 'Paired Global binding source guards failed'}
& node (Join-Path $PSScriptRoot 'check-native-field-context.cjs')
if($LASTEXITCODE -ne 0){throw 'Paired field-context source guards failed'}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$toolchain=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars=Join-Path $toolchain 'VC\Auxiliary\Build\vcvars64.bat'
$buildRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'build\field-context'
$vendor=Join-Path (Split-Path $PSScriptRoot -Parent) 'vendor'
New-Item -ItemType Directory -Force $buildRoot | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" /c "$PSScriptRoot\native-field-context.cpp" /Fo"$buildRoot\native-field-context.obj"
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" "$PSScriptRoot\native-field-context-check.cpp" /Fo"$buildRoot\native-field-context-check.obj" /Fe"$buildRoot\native-field-context-check.exe"
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$vendor" "$PSScriptRoot\native-runtime-static-context-check.cpp" /Fo"$buildRoot\native-runtime-static-context-check.obj" /Fe"$buildRoot\native-runtime-static-context-check.exe"
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'check.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Field context production/policy build failed'}
if($Run){& (Join-Path $buildRoot 'native-field-context-check.exe');if($LASTEXITCODE -ne 0){throw 'Field context routing checks failed'}}
if($Run){& (Join-Path $buildRoot 'native-runtime-static-context-check.exe');if($LASTEXITCODE -ne 0){throw 'Runtime static lease policy checks failed'}}
