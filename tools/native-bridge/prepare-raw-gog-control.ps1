param(
    [string]$SourceRoot='C:\Program Files\GOG Galaxy\Games\STONKS-9800 Stock Market Simulator',
    [switch]$VerifyOnly
)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest

# Preparation ONLY. No loader, patcher, game launch, original writes, registry
# changes or process/global environment changes. All output stays in ignored build.
$pins=@{
    'STONKS-9800.exe'='520417B997EB2BC170E954DB793887A342ED859C974BA4645BC539AE8D4BA1B3'
    'data.win'='C1B71A7C06CB69A9D6EBAF586264E4158A46F9290C630ED5460C143F1C058580'
}
$textPin='C5801386E0D75292227396E667CBA3CF4BF93E079EAA835558452CE7315E2159'
$SourceRoot=[IO.Path]::GetFullPath($SourceRoot).TrimEnd('\','/')
$buildRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot 'build'))
function Require-PlainPath([string]$Path,[bool]$Directory){
    $item=Get-Item -LiteralPath $Path -Force
    if($item.PSIsContainer -ne $Directory -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)){
        throw "Wrong path type or reparse point: $Path"
    }
}
function Require-Within([string]$Path,[string]$Parent){
    $full=[IO.Path]::GetFullPath($Path)
    if(!$full.StartsWith($Parent.TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){
        throw 'Path escaped its intended source/destination directory'
    }
}
function File-Hash([string]$Path){(Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash}
Require-PlainPath $SourceRoot $true
foreach($name in $pins.Keys){Require-PlainPath (Join-Path $SourceRoot $name) $false}

# Static PE inspection: the known stock executable has entry26ff0e4 and8
# sections. AuriePatcher's disposable copy adds .aurie and redirects entry.
$exePath=Join-Path $SourceRoot 'STONKS-9800.exe'
$bytes=[IO.File]::ReadAllBytes($exePath)
if($bytes.Length -lt 4096 -or [BitConverter]::ToUInt16($bytes,0) -ne 0x5a4d){throw 'Not a bounded PE executable'}
$pe=[BitConverter]::ToInt32($bytes,0x3c)
if($pe -lt 64 -or $pe -gt $bytes.Length-264 -or [BitConverter]::ToUInt32($bytes,$pe) -ne 0x4550){throw 'Invalid PE header'}
$opt=$pe+24
if([BitConverter]::ToUInt16($bytes,$opt) -ne 0x20b){throw 'Expected native x64 PE32+'}
$entry=[BitConverter]::ToUInt32($bytes,$opt+16)
$count=[BitConverter]::ToUInt16($bytes,$pe+6)
$first=$opt+[BitConverter]::ToUInt16($bytes,$pe+20)
if($count -lt 1 -or $count -gt 96 -or $first+$count*40 -gt $bytes.Length){throw 'Invalid native section table'}
$sections=@();$textHash=''
for($i=0;$i -lt $count;$i++){
    $a=$first+$i*40
    $name=[Text.Encoding]::ASCII.GetString($bytes,$a,8).TrimEnd([char]0)
    $sections+=$name
    if($name -eq '.text'){
        $length=[BitConverter]::ToUInt32($bytes,$a+16)
        $offset=[BitConverter]::ToUInt32($bytes,$a+20)
        if([long]$offset+$length -gt $bytes.Length){throw 'Unbounded native text section'}
        $sha=[Security.Cryptography.SHA256]::Create()
        try{$textHash=[Convert]::ToHexString($sha.ComputeHash($bytes,[int]$offset,[int]$length))}finally{$sha.Dispose()}
    }
}
if($sections -contains '.aurie'){
    throw ('Source executable is Aurie-patched (.aurie section, entry0x{0:x}). No copy prepared; no unpatch attempted.' -f $entry)
}
$sourceHashes=@{}
foreach($name in $pins.Keys){
    $sourceHashes[$name]=File-Hash (Join-Path $SourceRoot $name)
    if($sourceHashes[$name] -ne $pins[$name]){throw "Original pinned SHA256 mismatch: $name. No copy prepared; no patch/unpatch attempted."}
}
if($entry -ne 0x26ff0e4 -or $count -ne 8 -or $textHash -ne $textPin){throw 'Original pinned PE entry/section/text identity mismatch'}
$bytes=$null
if($VerifyOnly){
    [ordered]@{status='VERIFIED_STOCK_GOG';exeSha256=$sourceHashes['STONKS-9800.exe'];dataSha256=$sourceHashes['data.win'];textSha256=$textHash;entryRva=('0x{0:x}' -f $entry);aurieSection=$false}|ConvertTo-Json
    return
}

# Strict STOCK allowlist. Do not recursively copy the installation: that would
# carry mods, loader DLLs, flags, configs, logs or private save state into control.
# GOG platform/native extension DLLs below are stock game dependencies, not Aurie.
$rootFiles=@(
    'STONKS-9800.exe','data.win','stonks.csv','default480x480.png',
    'Galaxy64.dll','GOG_x64.dll','window_taskbar_x64.dll',
    'Logo.png','SmallLogo.png','splash.png','SplashScreen.png',
    'Square480x480Logo.png','StoreLogo.png',
    'credits_assets.txt','scribble_license.txt','THIRD_PARTY_NOTICES.txt'
)
$assetFolders=[ordered]@{
    backgrounds=@('.png')
    karaoke=@('.ogg','.song','.xmp')
    music=@('.ogg')
    names=@('.csv')
    palette=@('.png')
}
$relativeFiles=[Collections.Generic.List[string]]::new()
foreach($name in $rootFiles){Require-PlainPath (Join-Path $SourceRoot $name) $false;$relativeFiles.Add($name)}
foreach($folder in $assetFolders.Keys){
    $folderPath=Join-Path $SourceRoot $folder
    Require-PlainPath $folderPath $true
    foreach($item in Get-ChildItem -LiteralPath $folderPath -Recurse -Force){
        if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Reparse point in stock asset tree'}
        Require-Within $item.FullName $SourceRoot
        if(!$item.PSIsContainer){
            if($item.Extension.ToLowerInvariant() -notin $assetFolders[$folder]){throw "Unexpected file extension in stock asset folder: $folder"}
            $relativeFiles.Add([IO.Path]::GetRelativePath($SourceRoot,$item.FullName))
        }
    }
}
$parent=Join-Path $buildRoot 'raw-gog-control'
Require-Within $parent $buildRoot
if(Test-Path -LiteralPath $parent){Require-PlainPath $parent $true}else{[IO.Directory]::CreateDirectory($parent)|Out-Null}
$runRoot=Join-Path $parent ('gog-'+[DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss-fff')+'-'+[Guid]::NewGuid().ToString('N').Substring(0,8))
Require-Within $runRoot $parent
if(Test-Path -LiteralPath $runRoot){throw 'Fresh raw control directory already exists'}
$gameRoot=Join-Path $runRoot 'game'
$profileRoot=Join-Path $runRoot 'profile'
$roaming=Join-Path $profileRoot 'AppData\Roaming'
$local=Join-Path $profileRoot 'AppData\Local'
foreach($dir in @($gameRoot,$roaming,$local)){[IO.Directory]::CreateDirectory($dir)|Out-Null}
$copied=@()
foreach($relative in $relativeFiles){
    $source=Join-Path $SourceRoot $relative;$destination=Join-Path $gameRoot $relative
    Require-Within $source $SourceRoot;Require-Within $destination $gameRoot
    $expected=File-Hash $source
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($destination))|Out-Null
    [IO.File]::Copy($source,$destination,$false)
    if((File-Hash $destination) -ne $expected -or (File-Hash $source) -ne $expected){throw 'Stock asset/source copy integrity mismatch'}
    $copied+=[ordered]@{path=$relative;sha256=$expected;bytes=(Get-Item -LiteralPath $destination).Length}
}
foreach($name in $pins.Keys){
    if((File-Hash (Join-Path $gameRoot $name)) -ne $pins[$name] -or (File-Hash (Join-Path $SourceRoot $name)) -ne $pins[$name]){throw 'Pinned original/copy changed during preparation'}
}
if(@(Get-ChildItem -LiteralPath $gameRoot -Recurse -File).Count -ne $copied.Count){throw 'Unexpected file in clean raw control'}
# Environment is a reviewable process-local launch contract for ROOT to apply.
# No launch here. It requests fresh APPDATA/LOCALAPPDATA, without inventing game
# arguments. Effective native sandbox/profile use is NOT runtime-proved here.
$manifest=[ordered]@{
    schema=1;status='PREPARED_NOT_LAUNCHED';edition='GOG';sourceRoot=$SourceRoot
    gameRoot=$gameRoot;exePath=(Join-Path $gameRoot 'STONKS-9800.exe');workingDirectory=$gameRoot
    arguments=@();useShellExecute=$false;profileRoot=$profileRoot
    processEnvironment=[ordered]@{APPDATA=$roaming;LOCALAPPDATA=$local}
    effectiveNativeProfilePathVerified=$false;profileEnvironmentApplied=$false
    sourceExeSha256=$sourceHashes['STONKS-9800.exe'];sourceDataSha256=$sourceHashes['data.win']
    textSha256=$textHash;entryRva=('0x{0:x}' -f $entry);auriePatched=$false
    originalsUnchanged=$true;copyHashesVerified=$true
    excluded=@('mods','Aurie/YYTK/Meow DLLs','proxy loaders','configs including stock INI/XML','logs','native/private saves','test flags')
    files=$copied
}
$manifestPath=Join-Path $runRoot 'raw-control-manifest.json'
[IO.File]::WriteAllText($manifestPath,($manifest|ConvertTo-Json -Depth 8),[Text.UTF8Encoding]::new($false))
[ordered]@{status=$manifest.status;gameRoot=$gameRoot;manifest=$manifestPath;files=$copied.Count;originalsUnchanged=$true;launched=$false}|ConvertTo-Json
