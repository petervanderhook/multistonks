param(
    [Parameter(Mandatory)][string]$PackageDirectory,
    [Parameter(Mandatory)][string]$TestDirectory,
    [Parameter(Mandatory)][string]$GameDirectory,
    [ValidateSet('Steam','GOG')][string]$Edition='Steam'
)
$ErrorActionPreference='Stop'
$build=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\native-bridge\build'))
$package=[IO.Path]::GetFullPath($PackageDirectory)
$test=[IO.Path]::GetFullPath($TestDirectory)
if(!$test.StartsWith($build.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase) -or (Test-Path -LiteralPath $test)){throw 'Use a fresh ignored build directory for installer checks.'}
New-Item -ItemType Directory -Path $test | Out-Null
$root=Join-Path $test 'i'
$script:call=0
$script:checks=[Collections.Generic.List[string]]::new()
function Need([bool]$condition,[string]$message){if(!$condition){throw $message}}
function Check([string]$name,[bool]$condition){Need $condition $name; $script:checks.Add($name)}
function Hash([string]$file){(Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant()}
function Invoke-Setup([string[]]$Arguments,[bool]$Success=$true,[string]$From=$package){
    $script:call++
    $result=Join-Path $test ("call-$script:call.json")
    $argumentsWithResult=@($Arguments)+@('--result',$result)
    # This is ProcessStartInfo quoting, not shell evaluation. Test paths do not
    # contain quotes; no PowerShell/cmd command string is constructed.
    foreach($argument in $argumentsWithResult){Need (!$argument.Contains('"')) 'Quotes are not allowed in test arguments.'}
    $quoted=@($argumentsWithResult|ForEach-Object{'"'+$_+'"'})
    $process=Start-Process -FilePath (Join-Path $From 'Multistonks.exe') -ArgumentList $quoted -WindowStyle Hidden -PassThru
    if(!$process.WaitForExit(30000)){throw "Setup still running as PID $($process.Id); inspect that process before retrying."}
    Need (Test-Path -LiteralPath $result) 'Setup did not write its result.'
    $value=Get-Content -LiteralPath $result -Raw|ConvertFrom-Json
    Need (($process.ExitCode -eq 0) -eq $Success) "Unexpected setup exit: $($value.error)"
    Need ($value.ok -eq $Success) 'Setup result disagrees with expected outcome.'
    $value
}
$originalExe=Hash (Join-Path $GameDirectory 'STONKS-9800.exe')
$originalData=Hash (Join-Path $GameDirectory 'data.win')
$null=Invoke-Setup @('--install','--game',$GameDirectory,'--root',$root,'--edition',$Edition)
$world=Invoke-Setup @('--new-world','Installer preservation check','--root',$root)
Check 'New profile becomes the launcher selection' ((Get-Content -LiteralPath (Join-Path $root 'installation.json') -Raw|ConvertFrom-Json).selectedProfile -ceq $world.id)
$profile=Join-Path $root ('p\c-'+$world.id)
$metadata=Join-Path $profile 'mp-profile.json'
$settings=Join-Path $profile 'l\STONKS_9800\settings.ini'
$initial=[IO.File]::ReadAllText($settings)
Check 'New multiplayer charts default to absolute prices' ($initial -cmatch '(?m)^chart_pct="0\.000000"\r?$')
# Simulate the player choosing % so the preservation checks cover that preference.
[IO.File]::WriteAllText($settings,$initial.Replace('chart_pct="0.000000"','chart_pct="1.000000"'))
$profileHash=Hash $metadata
$settingsHash=Hash $settings
$canary=Join-Path $profile 'preservation-canary.txt'
$unknown=Join-Path $root 'game\unrecognized-user-note.txt'
[IO.File]::WriteAllText($canary,'Installer check: preserve this private profile file.')
[IO.File]::WriteAllText($unknown,'Installer check: preserve unknown game files.')
$canaryHash=Hash $canary
$unknownHash=Hash $unknown
$statePath=Join-Path $root 'installation.json'
$installedGame=Join-Path $root 'game\STONKS-9800.exe'
$preparedHash=Hash $installedGame
$mod=Join-Path $root 'game\mods\stonks_multiplayer.meow'
$cache=Join-Path $root 'payload\stonks_multiplayer.meow'
$manifest=Join-Path $root 'package.json'
$newHash=Hash $mod
[IO.File]::AppendAllText($mod,"`r`n-- Earlier test version`r`n")
$oldHash=Hash $mod
$denied=Invoke-Setup @('--update','--root',$root) $false
Check 'Update refused a local change before writing any files' ($denied.error -like '*local mod file changed*' -and (Hash $mod) -eq $oldHash -and !(Test-Path (Join-Path $root 'pending-update.json')))
# Represent a consistent earlier release in this disposable installation.
Copy-Item -LiteralPath $mod -Destination $cache -Force
foreach($file in $statePath,$manifest){
    [IO.File]::WriteAllText($file,[IO.File]::ReadAllText($file).Replace($newHash,$oldHash))
}
$lock=[IO.File]::Open($cache,'Open','Read','Read')
try {
    $null=Invoke-Setup @('--update','--root',$root) $false
    Check 'Interrupted update left a resumable journal' ((Test-Path (Join-Path $root 'pending-update.json')) -and (Hash $mod) -eq $newHash -and (Hash $cache) -eq $oldHash)
    $denied=Invoke-Setup @('--new-world','Interrupted','--root',$root) $false
    Check 'An unfinished update blocks world changes' ($denied.error -like '*unfinished*')
} finally {$lock.Dispose()}
$null=Invoke-Setup @('--update','--root',$root)
Check 'Retry completed the update with matching cache and executable' ((Hash $mod) -eq $newHash -and (Hash $cache) -eq $newHash -and (Hash $installedGame) -eq $preparedHash -and !(Test-Path (Join-Path $root 'pending-update.json')))
Check 'Update kept the selected profile' ((Get-Content -LiteralPath $statePath -Raw|ConvertFrom-Json).selectedProfile -ceq $world.id)
Check 'Update kept private files, chart preference and unrelated data' ((Hash $metadata) -eq $profileHash -and (Hash $settings) -eq $settingsHash -and (Hash $canary) -eq $canaryHash -and (Hash $unknown) -eq $unknownHash)
$null=Invoke-Setup @('--uninstall','--root',$root)
Check 'Uninstall preserved the private profile and display settings' ((Hash $canary) -eq $canaryHash -and (Hash $metadata) -eq $profileHash -and (Hash $settings) -eq $settingsHash)
Check 'Uninstall preserved an unknown game file' ((Hash $unknown) -eq $unknownHash)
Check 'Uninstall removed the recorded mod and game executable' (!(Test-Path -LiteralPath (Join-Path $root 'game\STONKS-9800.exe')) -and !(Test-Path -LiteralPath (Join-Path $root 'game\mods\Aurie\StonksMultiplayer.dll')))
$null=Invoke-Setup @('--install','--game',$GameDirectory,'--root',$root,'--edition',$Edition)
$state=Get-Content -LiteralPath $statePath -Raw|ConvertFrom-Json
Check 'Reinstall kept the selected profile' ($state.selectedProfile -ceq $world.id)
Check 'Reinstall retained the same world catalogue and profile bytes' ($state.worlds.Count -eq 1 -and $state.worlds[0].id -ceq $world.id -and (Hash $metadata) -eq $profileHash)
$stateBytes=[IO.File]::ReadAllBytes($statePath)
try {
    $state.files+=@([pscustomobject]@{path=('p/c-'+$world.id+'/preservation-canary.txt');sha256=$canaryHash})
    [IO.File]::WriteAllText($statePath,($state|ConvertTo-Json -Depth 8))
    $denied=Invoke-Setup @('--uninstall','--root',$root) $false
    Check 'A tampered ownership list cannot delete private profile files' ((Hash $canary) -eq $canaryHash -and (Test-Path -LiteralPath (Join-Path $root 'game\STONKS-9800.exe')) -and $denied.error -like '*outside installed game assets*')
} finally {[IO.File]::WriteAllBytes($statePath,$stateBytes)}
$changed=Join-Path $root 'game\credits_assets.txt'
[IO.File]::AppendAllText($changed,"`r`nInstaller preservation check.`r`n")
$changedHash=Hash $changed
$null=Invoke-Setup @('--uninstall','--root',$root)
Check 'Uninstall preserved a modified managed asset' ((Hash $changed) -eq $changedHash)
$denied=Invoke-Setup @('--install','--game',$GameDirectory,'--root',$root,'--edition',$Edition) $false
Check 'Reinstall refused to overwrite a modified asset before copying' ($denied.error -like '*would be overwritten*' -and (Hash $changed) -eq $changedHash -and !(Test-Path -LiteralPath (Join-Path $root 'game\STONKS-9800.exe')))
Move-Item -LiteralPath $changed -Destination (Join-Path $root 'preserved-modified-credits.txt')
$null=Invoke-Setup @('--install','--game',$GameDirectory,'--root',$root,'--edition',$Edition)
$badPackage=Join-Path $test 'bad-package'
New-Item -ItemType Directory -Path $badPackage | Out-Null
Copy-Item -LiteralPath (Join-Path $package 'Multistonks.exe'),(Join-Path $package 'package.json'),(Join-Path $package 'payload') -Destination $badPackage -Recurse
[IO.File]::AppendAllText((Join-Path $badPackage 'payload\stonks_multiplayer.meow'),'tampered')
$denied=Invoke-Setup @('--install','--game',$GameDirectory,'--root',(Join-Path $test 'b'),'--edition',$Edition) $false $badPackage
Check 'A changed payload was rejected before creating a game copy' ($denied.error -like '*checksum*' -and !(Test-Path -LiteralPath (Join-Path $test 'b')))
$otherEdition=if($Edition -eq 'Steam'){'GOG'}else{'Steam'}
$denied=Invoke-Setup @('--install','--game',$GameDirectory,'--root',(Join-Path $test 'e'),'--edition',$otherEdition) $false
Check 'A mismatched edition was rejected before creating a game copy' ($denied.error -like '*Unsupported or changed game files*' -and !(Test-Path -LiteralPath (Join-Path $test 'e')))
Check 'Original executable and game data stayed byte-identical' ((Hash (Join-Path $GameDirectory 'STONKS-9800.exe')) -eq $originalExe -and (Hash (Join-Path $GameDirectory 'data.win')) -eq $originalData)
Check 'Private profile files remained unchanged through every removal and reinstall' ((Hash $canary) -eq $canaryHash -and (Hash $metadata) -eq $profileHash -and (Hash $settings) -eq $settingsHash -and (Hash $unknown) -eq $unknownHash)
$proof=[ordered]@{ok=$true;observedUtc=[DateTime]::UtcNow.ToString('o');edition=$Edition;test=$test;package=$package;launcherSha256=Hash (Join-Path $package 'Multistonks.exe');checks=@($script:checks.ToArray());nativeGameplayQualified=$false}
[IO.File]::WriteAllText((Join-Path $test 'proof.json'),($proof|ConvertTo-Json -Depth 5))
$proof|ConvertTo-Json -Depth 5
