param(
    [Parameter(Mandatory)][ValidateSet('Steam','Gog')][string]$Edition,
    [Parameter(Mandatory)][string]$Executable,
    [ValidatePattern('^[a-zA-Z0-9-]{1,20}$')][string]$ProfileName=([Guid]::NewGuid().ToString('N').Substring(0,8)),
    [switch]$Launch,
    [string]$TestNamespace='',
    [switch]$Multiplayer
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'isolated-test-paths.ps1')
$paths=Get-IsolatedTestPaths -ToolsRoot $PSScriptRoot -Edition $Edition -TestNamespace $TestNamespace
# Original pinned runners first ExpandEnvironmentStringsW("%localappdata%"
# or "%appdata%") and use SHGetFolderPathW only when expansion is unchanged.
# GOG getter RVA23F2C40, Steam RVA2423350. No native file patches or unknown
# command-line flags. Both process-local variables are set before runner start.
$buildRoot=$paths.BuildRoot
$exePath=(Resolve-Path -LiteralPath $Executable).ProviderPath
$buildPrefix=$buildRoot.TrimEnd('\')+'\'
if (!$exePath.StartsWith($buildPrefix,[StringComparison]::OrdinalIgnoreCase) -or
    [IO.Path]::GetFileName($exePath) -ne 'STONKS-9800.exe') {
    throw 'Pass the existing isolated game executable under native-bridge/build.'
}
if($TestNamespace -and $exePath -ine $paths.Executable){throw 'Namespaced profile executable must match the exact isolated edition/namespace.'}
if($TestNamespace){
    $preparedPath=Join-Path $paths.TestRoot 'prepared-test.json'
    if(!(Test-Path -LiteralPath $preparedPath -PathType Leaf)){throw 'Namespaced isolated preparation manifest missing.'}
    $prepared=Get-Content -LiteralPath $preparedPath -Raw|ConvertFrom-Json
    Assert-IsolatedTestManifest -Paths $paths -Manifest $prepared
    if($prepared.executableSha256 -ine (Get-FileHash -LiteralPath $exePath -Algorithm SHA256).Hash){throw 'Namespaced executable does not match preparation manifest.'}
}
$profileRoot=Get-IsolatedProfileRoot -Paths $paths -ProfileName $ProfileName
if (!$profileRoot.StartsWith($buildPrefix,[StringComparison]::OrdinalIgnoreCase)) { throw 'Profile escaped the ignored build root.' }
if (Test-Path -LiteralPath $profileRoot) { throw 'Profile already exists; choose a fresh name. Existing profiles are preserved.' }
$localRoot=Join-Path $profileRoot 'l'
$roamingRoot=Join-Path $profileRoot 'r'
if ($localRoot.Length -gt 150 -or $roamingRoot.Length -gt 150) { throw 'Profile root is too long for the native runner folder buffer.' }
New-Item -ItemType Directory -Path $localRoot,$roamingRoot -Force | Out-Null
# Fresh development profiles use the game's own window preference. The native
# fullscreen default hides on focus loss, which prevents simultaneous client
# inspection. Seed only display/intro preferences, never progress or unlocks.
$nativeRoot=Join-Path $localRoot 'STONKS_9800'
New-Item -ItemType Directory -Path $nativeRoot -Force | Out-Null
$displaySettings=@'
[global]
fullscreen="0.000000"
sizescreen="2.000000"
window_custom_w="1440.000000"
window_custom_h="900.000000"
notfirstintro="1.000000"
chart_pct="0.000000"
'@
[IO.File]::WriteAllText((Join-Path $nativeRoot 'settings.ini'),$displaySettings,[Text.Encoding]::ASCII)
$manifest=[ordered]@{
    schema=1
    edition=$Edition
    testNamespace=$TestNamespace
    executable=$exePath
    executableSha256=(Get-FileHash -LiteralPath $exePath -Algorithm SHA256).Hash
    createdUtc=[DateTime]::UtcNow.ToString('o')
    localAppData=$localRoot
    appData=$roamingRoot
    mechanism='Process-local environment expanded by the original runner before SHGetFolderPathW fallback'
    runtimeVerified=$false
}
[IO.File]::WriteAllText((Join-Path $profileRoot 'profile.json'),($manifest | ConvertTo-Json),[Text.UTF8Encoding]::new($false))
if($Multiplayer){
    # Reuse the guarded metadata preparer; no binding, save adoption or launch.
    $null=& (Join-Path $PSScriptRoot 'prepare-multiplayer-profile.ps1') -Edition $Edition -NativeProfile $ProfileName -TestNamespace $TestNamespace
}
$processId=$null
if ($Launch) {
    $start=[Diagnostics.ProcessStartInfo]::new($exePath)
    $start.UseShellExecute=$false
    $start.Arguments='-inawindow'
    $start.WorkingDirectory=[IO.Path]::GetDirectoryName($exePath)
    $start.Environment['LOCALAPPDATA']=$localRoot
    $start.Environment['APPDATA']=$roamingRoot
    $start.Environment['STONKS_DEV_TEST_NAMESPACE']=$TestNamespace
    if ($Edition -eq 'Steam') {
        $start.Environment['SteamAppId']='1539140'
        $start.Environment['SteamGameId']='1539140'
    }
    $process=[Diagnostics.Process]::Start($start)
    if (!$process) { throw 'The isolated native profile launch did not create a process.' }
    $processId=$process.Id
}
# Never emit ProcessStartInfo.Environment: it contains unrelated inherited
# process values. Return fixed profile metadata and PID only.
[pscustomobject]@{
    Edition=$Edition
    TestNamespace=$TestNamespace
    ProfileRoot=$profileRoot
    LocalAppData=$localRoot
    AppData=$roamingRoot
    ProcessId=$processId
    Launched=[bool]$Launch
    RuntimeVerified=$false
}
