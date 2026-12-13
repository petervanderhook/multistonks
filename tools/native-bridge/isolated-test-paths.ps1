# Pure shared path/manifest guards. No directory creation, copying or process/UI calls.
function Get-IsolatedTestPaths {
    param(
        [Parameter(Mandatory)][string]$ToolsRoot,
        [Parameter(Mandatory)][ValidateSet('Steam','GOG')][string]$Edition,
        [AllowEmptyString()][string]$TestNamespace=''
    )
    if($TestNamespace.Length -gt 12 -or $TestNamespace -cnotmatch '^(?:[a-z][a-z0-9]*(?:-[a-z0-9]+)*)?\z'){
        throw 'TestNamespace must be empty or a lowercase alphanumeric suffix (max12, single internal hyphens).'
    }
    $buildRoot=[IO.Path]::GetFullPath((Join-Path $ToolsRoot 'build'))
    $editionName=if($Edition -ieq 'Steam'){'steam'}else{'gog'}
    $suffix=if($TestNamespace){'-'+$TestNamespace}else{''}
    $testRoot=[IO.Path]::GetFullPath((Join-Path $buildRoot ('smoke-'+$editionName+$suffix)))
    $prefix=$buildRoot.TrimEnd('\')+'\'
    if(!$testRoot.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)){throw 'Isolated test path escaped build root.'}
    [pscustomobject]@{
        BuildRoot=$buildRoot;TestRoot=$testRoot;Executable=(Join-Path $testRoot 'STONKS-9800.exe')
        TestNamespace=$TestNamespace;Edition=$Edition
        ProfilePrefix=($(if($Edition -ieq 'Steam'){'s'}else{'g'})+$suffix)
    }
}
function Get-IsolatedProfileRoot {
    param([Parameter(Mandatory)]$Paths,[Parameter(Mandatory)][string]$ProfileName)
    if($ProfileName -cnotmatch '^[a-zA-Z0-9-]{1,20}\z'){throw 'Invalid isolated native profile name.'}
    $profile=[IO.Path]::GetFullPath((Join-Path $Paths.BuildRoot ('p\'+$Paths.ProfilePrefix+'-'+$ProfileName)))
    if(!$profile.StartsWith($Paths.BuildRoot.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Profile escaped build root.'}
    $profile
}
function Assert-IsolatedTestManifest {
    param([Parameter(Mandatory)]$Paths,[Parameter(Mandatory)]$Manifest)
    if($Manifest.edition -ine $Paths.Edition){throw 'Isolated manifest edition mismatch.'}
    $hasNamespace=$null -ne $Manifest.PSObject.Properties['testNamespace']
    if(($hasNamespace -and ($Manifest.testNamespace -isnot [string] -or $Manifest.testNamespace -cne $Paths.TestNamespace)) -or (!$hasNamespace -and $Paths.TestNamespace)){
        throw 'Isolated manifest namespace mismatch.'
    }
    if($Manifest.PSObject.Properties['testRoot'] -and $Manifest.testRoot -ine $Paths.TestRoot){throw 'Isolated manifest directory mismatch.'}
}

# Pure validation. Equivalent runners retain the registered profile's image hash and
# private roots; the native profile still enforces its identity tags and lease.
function Assert-IsolatedNativeProfileManifest {
    param([Parameter(Mandatory)]$ProfilePaths,[Parameter(Mandatory)]$Manifest,
        [Parameter(Mandatory)][string]$ProfileName,[Parameter(Mandatory)][string]$RegisteredImageHash)
    $profileRoot=Get-IsolatedProfileRoot -Paths $ProfilePaths -ProfileName $ProfileName
    $hasNamespace=$null -ne $Manifest.PSObject.Properties['testNamespace']
    if(($hasNamespace -and ($Manifest.testNamespace -isnot [string] -or $Manifest.testNamespace -cne $ProfilePaths.TestNamespace)) -or (!$hasNamespace -and $ProfilePaths.TestNamespace)){throw 'Native profile namespace mismatch.'}
    $local=Join-Path $profileRoot 'l';$roaming=Join-Path $profileRoot 'r'
    if($RegisteredImageHash -cnotmatch '^[A-Fa-f0-9]{64}$' -or $Manifest.schema -ne 1 -or $Manifest.edition -ine $ProfilePaths.Edition -or
        $Manifest.executable -ine $ProfilePaths.Executable -or $Manifest.localAppData -ine $local -or $Manifest.appData -ine $roaming -or
        $Manifest.executableSha256 -ine $RegisteredImageHash){throw 'Native profile does not match its registered image and fixed private roots.'}
    [pscustomobject]@{Root=$profileRoot;Local=$local;Roaming=$roaming}
}
