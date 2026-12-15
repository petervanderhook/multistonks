param(
    [Parameter(Mandatory)][string]$OutputDirectory,
    [string]$Version='proton-227.2',
    [switch]$Release,
    [switch]$LauncherOnly
)
$ErrorActionPreference='Stop'
$repo=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$native=Join-Path $repo 'tools\native-bridge\build'
$output=[IO.Path]::GetFullPath($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory))
if(!$output.StartsWith($native.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Build packages inside the native-bridge/build folder.'}
if(Test-Path -LiteralPath $output){throw 'Choose a new package directory. Existing packages are preserved.'}
if($Version -notmatch '^[a-zA-Z0-9.-]{1,64}$'){throw 'Invalid package version.'}
$compiler=Join-Path ([Environment]::GetFolderPath('Windows')) 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if(!(Test-Path -LiteralPath $compiler)){throw 'The Windows x64 .NET Framework C# compiler is missing.'}
New-Item -ItemType Directory -Path $output | Out-Null
& $compiler /nologo /target:winexe "/win32icon:$(Join-Path $PSScriptRoot 'Multistonks.ico')" /platform:x64 /optimize+ /codepage:65001 /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.Web.Extensions.dll /r:System.Security.dll /r:System.IO.Compression.dll "/out:$(Join-Path $output 'Multistonks.exe')" (Join-Path $PSScriptRoot 'Multistonks.cs') (Join-Path $PSScriptRoot 'GitHubUpdates.cs')
if($LASTEXITCODE -ne 0){throw 'Launcher compilation failed.'}
if($LauncherOnly){Get-Item -LiteralPath (Join-Path $output 'Multistonks.exe');return}
# Keep release links and the archive's own checksum outside the ZIP.
$readme=Get-Content -Raw -LiteralPath (Join-Path $repo 'README.md')
$instructions=[regex]::Match($readme,'(?ms)^# MultiStonks for Steam Proton.*?(?=^## Proton [0-9.]+ checksums|\z)')
if(!$instructions.Success){throw 'Missing Proton instructions.'}
[IO.File]::WriteAllText((Join-Path $output 'README.md'),$instructions.Value,[Text.UTF8Encoding]::new($false))
# ZIPs built on Windows must still contain a Unix shell script.
$script=Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot 'Multistonks.sh')
[IO.File]::WriteAllText((Join-Path $output 'Multistonks.sh'),$script.Replace("`r`n","`n"),[Text.UTF8Encoding]::new($false))
$inputs=[ordered]@{
    'StonksMultiplayer.dll'=Join-Path $native 'StonksMultiplayer.dll'
    'stonks_multiplayer.meow'=Join-Path $repo 'mods\stonks_multiplayer.meow'
    'AurieCore.dll'=Join-Path $native 'deps\loaders\AurieCore.dll'
    'AuriePatcher.exe'=Join-Path $native 'deps\loaders\AuriePatcher.exe'
    'YYToolkit.dll'=Join-Path $native 'deps\loaders\YYToolkit.dll'
}
$pins=@{
    'AurieCore.dll'='18e3a1de980f487a6b3858b673d2030e96984dd96de3a047b43a263a5ba829ae'
    'AuriePatcher.exe'='4d3aec439dbba5209ad48fb0a40d6324406247fe678541df9031f5b89363d536'
    'YYToolkit.dll'='ae7809f136f9222e5f49393d7ce7c3ad4c375c171308e2414660946d4ba0378a'
}
$files=@(foreach($name in $inputs.Keys){
    $item=Get-Item -LiteralPath $inputs[$name]
    if($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)){throw "Expected an ordinary build input: $name"}
    $hash=(Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    if($pins.ContainsKey($name) -and $hash -cne $pins[$name]){throw "Pinned dependency changed: $name"}
    [ordered]@{name=$name;sha256=$hash}
})
New-Item -ItemType Directory -Path (Join-Path $output 'payload') | Out-Null
foreach($name in $inputs.Keys){Copy-Item -LiteralPath $inputs[$name] -Destination (Join-Path $output 'payload')}
if($Release){
    # MSVC and Mbed TLS include absolute __FILE__ strings in diagnostics.
    # Only relabel this checkout's source paths in read-only data. Keep
    # string lengths, executable code and loader binaries unchanged.
    $name='StonksMultiplayer.dll'
    $dll=Join-Path $output "payload\$name"
    $bytes=[IO.File]::ReadAllBytes($dll)
    $encoding=[Text.Encoding]::GetEncoding(28591)
    $root=(Split-Path $native -Parent)+'\'
    $neutral='X:\'+'source'.PadRight($root.Length-4,'_')+'\'
    $pe=[BitConverter]::ToInt32($bytes,60)
    $sections=$pe+24+[BitConverter]::ToUInt16($bytes,$pe+20)
    for($i=0;$i -lt [BitConverter]::ToUInt16($bytes,$pe+6);$i++){
        $p=$sections+40*$i
        if($encoding.GetString($bytes,$p,8).TrimEnd([char]0) -ne '.rdata'){continue}
        $start=[BitConverter]::ToInt32($bytes,$p+20)
        $size=[BitConverter]::ToInt32($bytes,$p+16)
        $block=$encoding.GetString($bytes,$start,$size)
        $pattern=[regex]::Escape($root)+'(?=(?:vendor|build\\deps)\\[^\x00]{1,240}\.(?:hpp|cpp|h|c)\x00)'
        $block=[regex]::Replace($block,$pattern,$neutral)
        if($block.Length -ne $size){throw 'Unexpected source path width'}
        $encoding.GetBytes($block).CopyTo($bytes,$start)
    }
    if($encoding.GetString($bytes) -match '(?i)[a-z]:\\Users\\'){throw 'Source path still present in packaged DLL'}
    [IO.File]::WriteAllBytes($dll,$bytes)
    ($files|Where-Object name -eq $name).sha256=(Get-FileHash -LiteralPath $dll).Hash.ToLowerInvariant()
}
$utf8=[Text.UTF8Encoding]::new($false)
$package=[ordered]@{schema=1;version=$Version;files=$files}
[IO.File]::WriteAllText((Join-Path $output 'package.json'),($package|ConvertTo-Json -Depth 5),$utf8)
New-Item -ItemType Directory -Path (Join-Path $output 'licenses') | Out-Null
Copy-Item -LiteralPath (Join-Path $repo 'tools\native-bridge\vendor\YYToolkit-LICENSE') -Destination (Join-Path $output 'licenses\Aurie-YYToolkit-AGPL-3.0.txt')
Copy-Item -LiteralPath (Join-Path $native 'deps\mbedtls-4.1.2\LICENSE') -Destination (Join-Path $output 'licenses\MbedTLS.txt')
[IO.File]::WriteAllText((Join-Path $output 'SOURCE.txt'),@'
Multistonks for Steam Proton
Build instructions are in tools/distribution/README.md. For published
builds, use the tag matching package.json and the dependency sources
attached to that release.
https://github.com/petervanderhook/multistonks/releases
No original game files, saves, identities or invitations are included.

Pinned dependencies
Aurie 2.0.2: https://github.com/AurieFramework/Aurie/tree/v2.0.2
YYToolkit runtime: https://github.com/AurieFramework/YYToolkit/tree/86c133dc7f4e87991dd2cb7f2eac056dc5f13124
YYToolkit SDK: https://github.com/AurieFramework/YYToolkit/tree/d5cc0078bfbfd5907884ad3fe0b3c6cbaa1c3f54
Mbed TLS 4.1.2: https://github.com/Mbed-TLS/mbedtls/tree/mbedtls-4.1.2
'@,$utf8)
Write-Output ([ordered]@{package=$output;version=$Version;files=$files;launcherSha256=(Get-FileHash -LiteralPath (Join-Path $output 'Multistonks.exe')).Hash.ToLowerInvariant()}|ConvertTo-Json -Depth 5)
