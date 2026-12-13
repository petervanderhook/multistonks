param(
    [Parameter(Mandatory)][ValidateSet('Steam','GOG')][string]$Edition,
    [string]$ModuleSource='',
    [string]$TestNamespace=''
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'isolated-test-paths.ps1')
$paths=Get-IsolatedTestPaths -ToolsRoot $PSScriptRoot -Edition $Edition -TestNamespace $TestNamespace
$testRoot=$paths.TestRoot
$executable=$paths.Executable
if(Get-Process -Name STONKS-9800 -ErrorAction SilentlyContinue|Where-Object{$_.Path -ieq $executable}){
    throw 'Close this isolated edition normally before staging a new module.'
}
$manifestPath=Join-Path $testRoot 'prepared-test.json'
if(!(Test-Path -LiteralPath $manifestPath -PathType Leaf)){throw 'Isolated preparation manifest missing.'}
$manifest=Get-Content -LiteralPath $manifestPath -Raw|ConvertFrom-Json
Assert-IsolatedTestManifest -Paths $paths -Manifest $manifest
if($manifest.PSObject.Properties['executableSha256'] -and $manifest.executableSha256 -ine (Get-FileHash -LiteralPath $executable -Algorithm SHA256).Hash){throw 'Prepared isolated executable hash mismatch.'}
$buildRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot 'build'))
if(!$ModuleSource){$ModuleSource=Join-Path $buildRoot 'StonksMultiplayer.dll'}
$ModuleSource=(Resolve-Path -LiteralPath $ModuleSource).ProviderPath
if(!$ModuleSource.StartsWith($buildRoot.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase) -or
    [IO.Path]::GetFileName($ModuleSource) -ne 'StonksMultiplayer.dll'){
    throw 'Alternate modules for regression isolation must stay inside the ignored build tree.'
}
$inputs=@(
    @($ModuleSource,(Join-Path $testRoot 'mods\Aurie\StonksMultiplayer.dll')),
    @((Join-Path $PSScriptRoot '..\..\mods\stonks_multiplayer.meow'),(Join-Path $testRoot 'mods\stonks_multiplayer.meow'))
)
$hashes=@()
foreach($pair in $inputs){
    $expected=(Get-FileHash -LiteralPath $pair[0] -Algorithm SHA256).Hash
    for($attempt=0;$attempt -lt 10;$attempt++){
        try{[IO.File]::Copy($pair[0],$pair[1],$true);break}
        catch [IO.IOException]{if($attempt -eq 9){throw};Start-Sleep -Milliseconds 100}
    }
    if((Get-FileHash -LiteralPath $pair[1] -Algorithm SHA256).Hash -ne $expected){throw 'Staged file did not match the intended source hash.'}
    $hashes+=$expected
}
$manifest.moduleSha256=$hashes[0];$manifest.uiSha256=$hashes[1]
[IO.File]::WriteAllText($manifestPath,($manifest|ConvertTo-Json),[Text.UTF8Encoding]::new($false))
[pscustomobject]@{edition=$Edition;testNamespace=$TestNamespace;moduleSha256=$hashes[0];uiSha256=$hashes[1];verified=$true}
