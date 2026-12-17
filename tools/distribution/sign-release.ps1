# Run as the Windows user who owns the release key. Never export its private part.
param([Parameter(Mandatory)][string]$Archive)
$ErrorActionPreference='Stop'
$zip=(Resolve-Path -LiteralPath $Archive).Path
if([IO.Path]::GetFileName($zip) -cnotmatch '^MultiStonks-(?:[1-9][0-9]*|Linux-[1-9][0-9]{0,5}(?:\.[1-9][0-9]{0,5})?)\.zip$'){throw 'Unexpected installer name'}
$p=[Security.Cryptography.CspParameters]::new(24)
$p.KeyContainerName='MultiStonks release signing v1'
$p.Flags=[Security.Cryptography.CspProviderFlags]::UseExistingKey
$rsa=[Security.Cryptography.RSACryptoServiceProvider]::new($p)
try {
    $source=Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot 'GitHubUpdates.cs')
    if(!$source.Contains($rsa.ToXmlString($false))){throw 'Key does not match launcher'}
    $data=[IO.File]::ReadAllBytes($zip)
    $signature=$rsa.SignData($data,[Security.Cryptography.HashAlgorithmName]::SHA256,[Security.Cryptography.RSASignaturePadding]::Pkcs1)
    $file=[IO.File]::Open("$zip.sig",'CreateNew','Write','None')
    try { $file.Write($signature,0,$signature.Length) } finally { $file.Dispose() }
    Get-FileHash -LiteralPath $zip,"$zip.sig"
} finally { $rsa.Dispose() }
