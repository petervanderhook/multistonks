param([string]$ToolchainRoot='', [switch]$Run)
$ErrorActionPreference='Stop'
$bridgeRoot=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (!$ToolchainRoot) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $ToolchainRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars=Join-Path $ToolchainRoot 'VC\Auxiliary\Build\vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) { throw 'MSVC toolchain missing' }
$tls=Join-Path $bridgeRoot 'build\deps\mbedtls-4.1.2'
$libraries=Join-Path $bridgeRoot 'build\deps\mbedtls-build'
$buildRoot=Join-Path $bridgeRoot 'build\pairing-check'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$batch=@"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /DNOMINMAX /I"$tls\include" /I"$tls\tf-psa-crypto\include" /I"$tls\tf-psa-crypto\drivers\builtin\include" /Fo"$buildRoot\\" "$PSScriptRoot\pairing-check.cpp" /link /OUT:"$buildRoot\pairing-check.exe" "$libraries\library\Release\mbedtls.lib" "$libraries\library\Release\mbedx509.lib" "$libraries\tf-psa-crypto\core\Release\tfpsacrypto.lib" bcrypt.lib ws2_32.lib
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'compile.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.Encoding]::ASCII)
& $env:ComSpec /d /c $batchPath
if($LASTEXITCODE){throw "Pairing check compilation failed"}
if(!$Run){return}
$exe=Join-Path $buildRoot 'pairing-check.exe'
$server=[Diagnostics.Process]::new()
$server.StartInfo.FileName=$exe
$server.StartInfo.UseShellExecute=$false
$server.StartInfo.CreateNoWindow=$true
$server.StartInfo.RedirectStandardOutput=$true
try{
    if(!$server.Start()){throw 'Test host failed'}
    $line=$server.StandardOutput.ReadLine()
    if(!$line){throw 'No port from test host'}
    & $exe $line
    if($LASTEXITCODE){throw "Pairing step failed ($LASTEXITCODE)"}
    if(!$server.WaitForExit(5000) -or $server.ExitCode){throw "Host did not recognize paired guest twice"}
    'PASS IP-only join, silent clock timeout, host and offline slots reserved, saved player reconnected'
}finally{
    if(!$server.HasExited){$server.Kill()}
    $server.Dispose()
}
