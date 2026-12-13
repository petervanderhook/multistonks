param(
    [Parameter(Mandatory)][ValidateSet('Steam','GOG')][string]$Edition,
    [ValidatePattern('^[a-zA-Z0-9-]{1,20}$')][string]$NativeProfile='',
    [string]$TestNamespace='',
    [string]$ProfileSourceNamespace,
    [switch]$WaitForExit,
    [int]$ExistingWorldWorkerPid=0
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'isolated-test-paths.ps1')
$paths=Get-IsolatedTestPaths -ToolsRoot $PSScriptRoot -Edition $Edition -TestNamespace $TestNamespace
$testRoot=$paths.TestRoot
$executable=$paths.Executable
$profilePaths=$paths
if($PSBoundParameters.ContainsKey('ProfileSourceNamespace')){
    if(!$NativeProfile){throw 'An explicit existing native profile is required for profile-source reuse.'}
    $profilePaths=Get-IsolatedTestPaths -ToolsRoot $PSScriptRoot -Edition $Edition -TestNamespace $ProfileSourceNamespace
    if($profilePaths.TestNamespace -cne $TestNamespace){
        $optIn=Join-Path $testRoot 'native-local-profile-reuse.enabled'
        if(!(Test-Path -LiteralPath $optIn -PathType Leaf) -or ((Get-Item -LiteralPath $optIn).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Equivalent-runner reuse requires its explicit ordinary local marker.'}
        $sourceManifest=Get-Content -LiteralPath (Join-Path $profilePaths.TestRoot 'prepared-test.json') -Raw|ConvertFrom-Json
        Assert-IsolatedTestManifest -Paths $profilePaths -Manifest $sourceManifest
        $sourceHash=(Get-FileHash -LiteralPath $profilePaths.Executable -Algorithm SHA256).Hash
        if($sourceManifest.executableSha256 -ine $sourceHash){throw 'Registered prepared game image changed.'}
    }
}
if($TestNamespace -and !$NativeProfile){throw 'Namespaced tests require an explicitly prepared fresh native profile.'}
foreach($relative in @('STONKS-9800.exe','prepared-test.json','mods\Native\AurieCore.dll','mods\Aurie\YYToolkit.dll','mods\Aurie\StonksMultiplayer.dll')){
    if(!(Test-Path -LiteralPath (Join-Path $testRoot $relative) -PathType Leaf)){throw ('Missing isolated test input: '+$relative)}
}
$prepared=Get-Content -LiteralPath (Join-Path $testRoot 'prepared-test.json') -Raw|ConvertFrom-Json
Assert-IsolatedTestManifest -Paths $paths -Manifest $prepared
if($prepared.PSObject.Properties['executableSha256'] -and $prepared.executableSha256 -ine (Get-FileHash -LiteralPath $executable -Algorithm SHA256).Hash){throw 'Prepared isolated executable hash mismatch.'}
$registeredImageHash=(Get-FileHash -LiteralPath $profilePaths.Executable -Algorithm SHA256).Hash
if($profilePaths.TestNamespace -cne $TestNamespace){
    # Aurie embeds a copy-specific absolute loader path in each patched image.
    # Check both prepared images independently, then compare their original
    # game fingerprints. Native OpenCurrentProcess also requires its explicitly
    # approved root pair and pinned code/data build before accepting the alias.
    if($sourceManifest.sourceExeSha256 -cnotmatch '^[A-Fa-f0-9]{64}$' -or
        $sourceManifest.sourceExeSha256 -ine $prepared.sourceExeSha256 -or
        $sourceManifest.sourceDataSha256 -ine $prepared.sourceDataSha256 -or
        $sourceManifest.sourceDataSha256 -ine (Get-FileHash -LiteralPath (Join-Path $profilePaths.TestRoot 'data.win')).Hash -or
        $prepared.sourceDataSha256 -ine (Get-FileHash -LiteralPath (Join-Path $testRoot 'data.win')).Hash){throw 'Equivalent runner original game fingerprints differ.'}
}
$multiplayerRequested=Test-Path -LiteralPath (Join-Path $testRoot 'native-client-characters.enabled') -PathType Leaf
if($multiplayerRequested -and !$NativeProfile){
    throw "This multiplayer-enabled isolated runner requires an explicit native profile. Prepare one with prepare-native-profile.ps1 -Edition $Edition -Executable '$executable' -ProfileName '<fresh-profile>' -TestNamespace '$TestNamespace' -Multiplayer, then launch with -NativeProfile '<fresh-profile>'."
}
if($multiplayerRequested){
    $mpProfileRoot=Get-IsolatedProfileRoot -Paths $profilePaths -ProfileName $NativeProfile
    if(!(Test-Path -LiteralPath (Join-Path $mpProfileRoot 'mp-profile.json') -PathType Leaf)){
        throw "Multiplayer profile metadata is missing; the client cannot create a character. Run: & '$PSScriptRoot\prepare-multiplayer-profile.ps1' -Edition $Edition -NativeProfile '$NativeProfile' -TestNamespace '$TestNamespace'. Alternatively prepare a fresh profile with prepare-native-profile.ps1 -Multiplayer. Existing profiles and saves are preserved."
    }
}
$existing=Get-Process -Name STONKS-9800 -ErrorAction SilentlyContinue | Where-Object {$_.Path -ieq $executable}
if($ExistingWorldWorkerPid -lt 0){throw 'Invalid existing worker PID'}
if($existing){
    # Reopening an owned player must not stop its separate world. This script
    # never updates the installed image/mods; the caller explicitly names the
    # one already inspected live worker. Native profile leases and TLS still
    # reject a reused active profile/identity.
    if(!$NativeProfile -or !$TestNamespace -or @($existing).Count -ne 1 -or $existing.Id -ne $ExistingWorldWorkerPid){
        throw 'The isolated edition is already running; inspect it before launching another copy.'
    }
}elseif($ExistingWorldWorkerPid){throw 'The expected existing world worker is not live'}
$start=[Diagnostics.ProcessStartInfo]::new($executable)
$start.UseShellExecute=$false
$start.WorkingDirectory=$testRoot
$start.Arguments='-inawindow'
$start.RedirectStandardOutput=$WaitForExit.IsPresent
$start.RedirectStandardError=$WaitForExit.IsPresent
$start.Environment['STONKS_DEV_TEST_NAMESPACE']=$TestNamespace
    if($NativeProfile){
        $profileRoot=Get-IsolatedProfileRoot -Paths $profilePaths -ProfileName $NativeProfile
        $manifestPath=Join-Path $profileRoot 'profile.json'
        if(!(Test-Path -LiteralPath $manifestPath -PathType Leaf)){throw 'Prepare the isolated native profile first.'}
        $profile=Get-Content -LiteralPath $manifestPath -Raw|ConvertFrom-Json
        $roots=Assert-IsolatedNativeProfileManifest -ProfilePaths $profilePaths -Manifest $profile -ProfileName $NativeProfile -RegisteredImageHash $registeredImageHash
        $expectedLocal=$roots.Local;$expectedRoaming=$roots.Roaming
        foreach($directory in @($expectedLocal,$expectedRoaming)){
            if(!(Test-Path -LiteralPath $directory -PathType Container)){throw 'Native profile directory is missing.'}
        }
        $start.Environment['LOCALAPPDATA']=$expectedLocal
        $start.Environment['APPDATA']=$expectedRoaming
    }
    # This Steam build removes steam_appid.txt on startup. A process-local App
    # ID context keeps this licensed development launch in the isolated copy.
    # No machine/user environment settings or original game files are changed.
    if($Edition -eq 'Steam'){$start.Environment['SteamAppId']='1539140';$start.Environment['SteamGameId']='1539140'}
    # Match the verified fresh-profile launcher, with no shell intermediary or
    # forced initial ShowWindow state and no mutation of the parent's environment.
    $game=[Diagnostics.Process]::Start($start)
    if(!$game){throw 'The isolated game process did not start.'}
    $stdoutFile=$null;$stderrFile=$null
    if($WaitForExit){
        # Drain immediately, before waiting or returning control. Native Create
        # uses synchronous stdout writes and can fill an inherited tool pipe.
        $outputPrefix=Join-Path $testRoot ('native-output-'+$game.Id+'-'+[DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffffff'))
        $stdoutFile=[IO.File]::Open($outputPrefix+'.stdout.log',[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::Read)
        $stderrFile=[IO.File]::Open($outputPrefix+'.stderr.log',[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::Read)
        $stdoutDrain=$game.StandardOutput.BaseStream.CopyToAsync($stdoutFile)
        $stderrDrain=$game.StandardError.BaseStream.CopyToAsync($stderrFile)
    }
    [ordered]@{edition=$Edition;testNamespace=$TestNamespace;processId=$game.Id;executable=$executable;windowVerification='Use current window inventory before input'} | ConvertTo-Json
    if($WaitForExit){
        try{
            $game.WaitForExit()
            [Threading.Tasks.Task]::WaitAll([Threading.Tasks.Task[]]@($stdoutDrain,$stderrDrain))
            [ordered]@{isolatedGameExitCode=$game.ExitCode;processId=$game.Id}|ConvertTo-Json
        }finally{
            if($stdoutFile){$stdoutFile.Dispose()}
            if($stderrFile){$stderrFile.Dispose()}
        }
    }
