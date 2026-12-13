param([switch]$Run)
$ErrorActionPreference='Stop'
$buildRoot=Join-Path $PSScriptRoot 'build/after-load-post'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
# Compile exactly the actual production DATA predicates/order helper, rather
# than importing unrelated live creation/store integrations into this fixture.
$source=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'native-host-opening.cpp'))
$start=$source.IndexOf('namespace loadpost {')
$end=$source.IndexOf('bool Readable(', $start)
if($start -lt 0 -or $end -le $start){throw 'Production helper boundary absent'}
$helper="#include <climits>`nnamespace stonks::hostopening {using YYTK::CInstance;`n"+$source.Substring($start,$end-$start)+"`n}`n"
[IO.File]::WriteAllText((Join-Path $buildRoot 'production-loadpost.inc'),$helper,[Text.UTF8Encoding]::new($false))
$bridge=Split-Path $PSScriptRoot -Parent
$vcvars='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
$batch=@"
@echo off
call "$vcvars" >nul
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"$bridge\vendor" "$PSScriptRoot\native-host-opening-load-post-check.cpp" /Fo"$buildRoot\\" /link /OUT:"$buildRoot\native-host-opening-load-post-check.exe" user32.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'data-check.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE -ne 0){throw 'Observer production DATA fixture compile failed'}
if($Run){& (Join-Path $buildRoot 'native-host-opening-load-post-check.exe');if($LASTEXITCODE -ne 0){throw 'Observer DATA fixture failed'}}
