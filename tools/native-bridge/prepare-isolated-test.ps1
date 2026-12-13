param(
    [ValidateSet('Steam','GOG')][string]$Edition='GOG',
    [string]$SourceRoot='',
    [switch]$Timing,
    [switch]$NativeTrace,
    [string]$TestNamespace=''
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'isolated-test-paths.ps1')
$paths=Get-IsolatedTestPaths -ToolsRoot $PSScriptRoot -Edition $Edition -TestNamespace $TestNamespace
if(!$SourceRoot){$SourceRoot=if($Edition -eq 'Steam'){'C:\Program Files (x86)\Steam\steamapps\common\STONKS-9800'}else{'C:\Program Files\GOG Galaxy\Games\STONKS-9800 Stock Market Simulator'}}
$SourceRoot=[IO.Path]::GetFullPath($SourceRoot)
$buildRoot=$paths.BuildRoot
$testRoot=$paths.TestRoot
if($SourceRoot -ieq $buildRoot -or $SourceRoot.StartsWith($buildRoot.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase) -or
    $testRoot.StartsWith($SourceRoot.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)){
    throw 'Prepare a new namespace from the original installation, never an earlier test clone.'
}
$dll=Join-Path $buildRoot 'StonksMultiplayer.dll'
$loaders=Join-Path $buildRoot 'deps\loaders'
foreach($file in @($dll,(Join-Path $SourceRoot 'STONKS-9800.exe'),(Join-Path $SourceRoot 'data.win'))){if(!(Test-Path -LiteralPath $file)){throw "Missing input: $file"}}
if(Test-Path -LiteralPath $testRoot){throw 'Isolated test directory already exists; inspect its state before replacing anything.'}
foreach($asset in @(@('AurieCore.dll','18e3a1de980f487a6b3858b673d2030e96984dd96de3a047b43a263a5ba829ae'),@('AuriePatcher.exe','4d3aec439dbba5209ad48fb0a40d6324406247fe678541df9031f5b89363d536'),@('YYToolkit.dll','ae7809f136f9222e5f49393d7ce7c3ad4c375c171308e2414660946d4ba0378a'))){
    if((Get-FileHash -LiteralPath (Join-Path $loaders $asset[0]) -Algorithm SHA256).Hash -ne $asset[1]){throw ('Pinned loader hash mismatch: '+$asset[0])}
}
# Call the compiled fingerprint guard without installing hooks or launching a game.
if(!('StonksLocalBuildProbe' -as [type])){Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class StonksLocalBuildProbe {
 [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern IntPtr LoadLibraryExW(string path,IntPtr reserved,uint flags);
 [DllImport("kernel32.dll",CharSet=CharSet.Ansi)] static extern IntPtr GetProcAddress(IntPtr module,string name);
 [DllImport("kernel32.dll")] static extern bool FreeLibrary(IntPtr module);
 [UnmanagedFunctionPointer(CallingConvention.Cdecl,CharSet=CharSet.Unicode)] delegate int Probe([MarshalAs(UnmanagedType.LPWStr)] string path);
 public static int Check(string dll,string executable){IntPtr m=LoadLibraryExW(dll,IntPtr.Zero,0x100|0x800);if(m==IntPtr.Zero)throw new Exception("Probe DLL could not load");try{IntPtr p=GetProcAddress(m,"stonks_mp_probe_build");if(p==IntPtr.Zero)throw new Exception("Probe export missing");return Marshal.GetDelegateForFunctionPointer<Probe>(p)(executable);}finally{FreeLibrary(m);}}
}
'@}
$expected=if($Edition -eq 'Steam'){1}else{2}
$sourceExe=Join-Path $SourceRoot 'STONKS-9800.exe'
if([StonksLocalBuildProbe]::Check($dll,$sourceExe) -ne $expected){throw 'Unsupported original executable/data pair; no test copy prepared.'}
$sourceExeHash=(Get-FileHash -LiteralPath $sourceExe -Algorithm SHA256).Hash
$sourceDataHash=(Get-FileHash -LiteralPath (Join-Path $SourceRoot 'data.win') -Algorithm SHA256).Hash
New-Item -ItemType Directory -Path $testRoot -Force | Out-Null
Get-ChildItem -LiteralPath $SourceRoot | Copy-Item -Destination $testRoot -Recurse
New-Item -ItemType Directory -Path (Join-Path $testRoot 'mods\Native'),(Join-Path $testRoot 'mods\Aurie') -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $loaders 'AurieCore.dll') -Destination (Join-Path $testRoot 'mods\Native\AurieCore.dll')
Copy-Item -LiteralPath (Join-Path $loaders 'YYToolkit.dll') -Destination (Join-Path $testRoot 'mods\Aurie\YYToolkit.dll')
Copy-Item -LiteralPath $dll -Destination (Join-Path $testRoot 'mods\Aurie\StonksMultiplayer.dll')
Copy-Item -LiteralPath (Join-Path $PSScriptRoot '..\..\mods\stonks_multiplayer.meow') -Destination (Join-Path $testRoot 'mods\stonks_multiplayer.meow')
# A file alone is not enabled by the native mod loader. This fresh isolated
# copy loads only the mod under test; the original installation is not edited.
$modConfig=[ordered]@{mods=@([ordered]@{name='stonks_multiplayer';enabled=$true;description='';author='';path='mods/stonks_multiplayer.meow'});schema_version=3.0}
[IO.File]::WriteAllText((Join-Path $testRoot 'mods\mods_config.json'),($modConfig|ConvertTo-Json -Depth 5),[Text.UTF8Encoding]::new($false))
foreach($flag in @('native-clock-probe.enabled','native-session-probe.enabled')){[IO.File]::WriteAllText((Join-Path $testRoot $flag),'')}
# The measured daily stall is dominated by native trace output. Fresh test
# copies use the verified, settlement-scoped trace whitelist by default, so a
# new machine/copy does not silently lose the fix. NativeTrace retains the
# original logging for diagnostics; neither option changes simulation work.
# The current hook shares its lifecycle with the low-volume timing observer.
if($Timing -or !$NativeTrace){[IO.File]::WriteAllText((Join-Path $testRoot 'native-day-timing.enabled'),'')}
if(!$NativeTrace){
    foreach($flag in @('native-day-fast-trace.enabled','native-day-fast-company-trace.enabled','native-day-quiet-settlement.enabled')){
        [IO.File]::WriteAllText((Join-Path $testRoot $flag),'')
    }
}
# Patch only the fresh disposable copy, never the source installation.
& (Join-Path $loaders 'AuriePatcher.exe') (Join-Path $testRoot 'STONKS-9800.exe') (Join-Path $testRoot 'mods\Native\AurieCore.dll') install
if($LASTEXITCODE -ne 0){throw 'Isolated loader patch failed'}
if([StonksLocalBuildProbe]::Check($dll,(Join-Path $testRoot 'STONKS-9800.exe')) -ne $expected){throw 'Patched isolated copy failed the native build guard'}
if((Get-FileHash -LiteralPath $sourceExe -Algorithm SHA256).Hash -ne $sourceExeHash -or (Get-FileHash -LiteralPath (Join-Path $SourceRoot 'data.win') -Algorithm SHA256).Hash -ne $sourceDataHash){throw 'Original input files changed during preparation'}
$manifest=[ordered]@{edition=$Edition;testNamespace=$TestNamespace;testRoot=$testRoot;sourceRoot=$SourceRoot;sourceExeSha256=$sourceExeHash;sourceDataSha256=$sourceDataHash;executableSha256=(Get-FileHash -LiteralPath $paths.Executable -Algorithm SHA256).Hash;moduleSha256=(Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash;uiSha256=(Get-FileHash -LiteralPath (Join-Path $testRoot 'mods\stonks_multiplayer.meow') -Algorithm SHA256).Hash;originalsUnchanged=$true}
[IO.File]::WriteAllText((Join-Path $testRoot 'prepared-test.json'),($manifest|ConvertTo-Json),[Text.UTF8Encoding]::new($false))
Write-Output "Prepared isolated $Edition copy: $testRoot"
