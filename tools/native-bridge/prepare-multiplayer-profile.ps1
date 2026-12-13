param(
    [Parameter(Mandatory)][ValidateSet('Steam','GOG')][string]$Edition,
    [Parameter(Mandatory)][ValidatePattern('^[a-zA-Z0-9-]{1,20}$')][string]$NativeProfile,
    [string]$TestNamespace=''
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'isolated-test-paths.ps1')
$paths=Get-IsolatedTestPaths -ToolsRoot $PSScriptRoot -Edition $Edition -TestNamespace $TestNamespace
$profileRoot=Get-IsolatedProfileRoot -Paths $paths -ProfileName $NativeProfile
$manifestPath=Join-Path $profileRoot 'profile.json'
if(!(Test-Path -LiteralPath $manifestPath -PathType Leaf)){throw 'Prepare the isolated native profile first.'}
$profile=Get-Content -LiteralPath $manifestPath -Raw|ConvertFrom-Json
$local=Join-Path $profileRoot 'l';$roaming=Join-Path $profileRoot 'r'
$hasNamespace=$null -ne $profile.PSObject.Properties['testNamespace']
if($profile.schema -ne 1 -or $profile.edition -ine $Edition -or $profile.executable -ine $paths.Executable -or
    $profile.localAppData -ine $local -or $profile.appData -ine $roaming -or
    ($hasNamespace -and $profile.testNamespace -cne $TestNamespace) -or (!$hasNamespace -and $TestNamespace)){
    throw 'Prepared native profile edition/namespace/executable/roots mismatch.'
}
foreach($directory in @($profileRoot,$local,$roaming)){
    $item=Get-Item -LiteralPath $directory
    if(!$item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Native profile directories must be real local directories.'}
}
$imageHash=(Get-FileHash -LiteralPath $paths.Executable -Algorithm SHA256).Hash.ToLowerInvariant()
if($profile.executableSha256 -ine $imageHash){throw 'Prepared native executable changed.'}
$path=Join-Path $profileRoot 'mp-profile.json'
$editionNumber=if($Edition -ieq 'Steam'){1}else{2}
if(Test-Path -LiteralPath $path){
    $old=Get-Content -LiteralPath $path -Raw|ConvertFrom-Json
    $keys=@($old.PSObject.Properties.Name | Sort-Object)
    $expected=@('schema','edition','executable','executableSha256','localAppData','appData','nonce' | Sort-Object)
    if(($keys -join ',') -cne ($expected -join ',') -or $old.schema -ne 1 -or $old.edition -ne $editionNumber -or $old.executable -ine $paths.Executable -or
        $old.executableSha256 -cne $imageHash -or $old.localAppData -ine $local -or $old.appData -ine $roaming -or
        $old.nonce -cnotmatch '^[0-9a-f]{32}\z' -or $old.nonce -ceq ('0'*32)){
        throw 'Existing multiplayer profile metadata conflicts; it is preserved.'
    }
    $result='Existing'
}else{
    $nonceBytes=[byte[]]::new(16)
    $nonceGenerator=[Security.Cryptography.RandomNumberGenerator]::Create()
    try{$nonceGenerator.GetBytes($nonceBytes)}finally{$nonceGenerator.Dispose()}
    $nonce=[Convert]::ToHexString($nonceBytes).ToLowerInvariant()
    $data=[ordered]@{schema=1;edition=$editionNumber;executable=$paths.Executable;executableSha256=$imageHash;
        localAppData=$local;appData=$roaming;nonce=$nonce}
    $bytes=[Text.UTF8Encoding]::new($false).GetBytes(($data|ConvertTo-Json -Compress))
    if($bytes.Length -gt 4096){throw 'Multiplayer profile metadata exceeds the fixed runtime budget.'}
    $file=[IO.File]::Open($path,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::Read)
    try{$file.Write($bytes,0,$bytes.Length);$file.Flush($true)}finally{$file.Dispose()}
    $result='PreparedPendingBinding'
}
# Reserve a private, empty history container before launch. The runtime worker
# validates it again and separates immutable capture origins inside it.
$historyRoot=Join-Path $profileRoot 'host-day-history'
if(!(Test-Path -LiteralPath $historyRoot)){
    New-Item -ItemType Directory -Path $historyRoot | Out-Null
}
$historyItem=Get-Item -LiteralPath $historyRoot
if(!$historyItem.PSIsContainer -or ($historyItem.Attributes -band [IO.FileAttributes]::ReparsePoint)){
    throw 'Host day history must be a real private directory.'
}
# Metadata and the private history container only. Existing history is retained.
# No native files, launch, environment switch, save adoption,
# world/player binding, grants or credentials are written or emitted here.
[pscustomobject]@{Edition=$Edition;TestNamespace=$TestNamespace;NativeProfile=$NativeProfile;
    Metadata=$result;RuntimeVerified=$false;Launched=$false}
