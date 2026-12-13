# Pure path/manifest checks plus source parsing. Does not prepare/copy/stage,
# enumerate processes/windows, run AutoHotkey or launch/control any game.
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'isolated-test-paths.ps1')
$script:namespaceChecks=0
function Check-Namespace([bool]$Condition,[string]$Message){
    $script:namespaceChecks++
    if(!$Condition){throw ('Namespace check failed: '+$Message)}
}
function Must-RejectNamespace([scriptblock]$Action){
    $rejected=$false
    try{& $Action | Out-Null}catch{$rejected=$true}
    Check-Namespace $rejected 'Expected rejection'
}
$expectedBuild=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot 'build'))
foreach($edition in @('Steam','GOG')){
    $editionLower=$edition.ToLowerInvariant()
    $prefix=if($edition -eq 'Steam'){'s'}else{'g'}
    foreach($namespace in @('','wave2','a','a-b2','a12345678901')){
        $paths=Get-IsolatedTestPaths -ToolsRoot $PSScriptRoot -Edition $edition -TestNamespace $namespace
        $suffix=if($namespace){'-'+$namespace}else{''}
        Check-Namespace ($paths.TestRoot -ceq (Join-Path $expectedBuild ('smoke-'+$editionLower+$suffix))) 'Exact clone path'
        Check-Namespace ($paths.Executable -ceq (Join-Path $paths.TestRoot 'STONKS-9800.exe')) 'Exact executable'
        Check-Namespace ((Get-IsolatedProfileRoot -Paths $paths -ProfileName 'year01') -ceq (Join-Path $expectedBuild ('p\'+$prefix+$suffix+'-year01'))) 'Distinct profile path'
        $manifest=[pscustomobject]@{edition=$edition;testNamespace=$namespace;testRoot=$paths.TestRoot}
        Assert-IsolatedTestManifest -Paths $paths -Manifest $manifest
        Check-Namespace $true 'Correct manifest accepted'
        Must-RejectNamespace {Assert-IsolatedTestManifest -Paths $paths -Manifest ([pscustomobject]@{edition=$edition;testNamespace='wrong';testRoot=$paths.TestRoot})}
        Must-RejectNamespace {Assert-IsolatedTestManifest -Paths $paths -Manifest ([pscustomobject]@{edition=$edition;testNamespace=$namespace;testRoot=$paths.TestRoot+'-other'})}
    }
}
foreach($invalid in @('../old','..','wave/2','wave\2','wave:2','wave_2','Wave2','0wave','-wave','wave-','wave--2','a123456789012','a b','a.b',"a`n","a`r",'a%2fb',"a`0")){
    Must-RejectNamespace {Get-IsolatedTestPaths -ToolsRoot $PSScriptRoot -Edition Steam -TestNamespace $invalid}
}
$legacy=Get-IsolatedTestPaths -ToolsRoot $PSScriptRoot -Edition Steam
$wave2=Get-IsolatedTestPaths -ToolsRoot $PSScriptRoot -Edition Steam -TestNamespace wave2
Assert-IsolatedTestManifest -Paths $legacy -Manifest ([pscustomobject]@{edition='Steam'})
Check-Namespace ($legacy.TestRoot -cne $wave2.TestRoot) 'No legacy clone reuse'
Must-RejectNamespace {Assert-IsolatedTestManifest -Paths $wave2 -Manifest ([pscustomobject]@{edition='Steam'})}
Must-RejectNamespace {Assert-IsolatedTestManifest -Paths $wave2 -Manifest ([pscustomobject]@{edition='GOG';testNamespace='wave2'})}
Must-RejectNamespace {Assert-IsolatedTestManifest -Paths $wave2 -Manifest ([pscustomobject]@{edition='Steam';testNamespace=@('wave2')})}
foreach($invalid in @('..','../p','x\y','x:y','a12345678901234567890',"a`n")){
    Must-RejectNamespace {Get-IsolatedProfileRoot -Paths $wave2 -ProfileName $invalid}
}
$scripts=@('prepare-isolated-test.ps1','prepare-native-profile.ps1','start-isolated-test.ps1','stage-isolated-build.ps1','close-isolated-test.ps1','invoke-game-input.ps1')
foreach($name in $scripts){
    $file=Join-Path $PSScriptRoot $name
    $parseTokens=$null;$parseErrors=$null
    $ast=[Management.Automation.Language.Parser]::ParseFile($file,[ref]$parseTokens,[ref]$parseErrors)
    Check-Namespace ($parseErrors.Count -eq 0) ($name+' parses')
    Check-Namespace ($ast.ParamBlock.Parameters.Name.VariablePath.UserPath -contains 'TestNamespace') ($name+' namespace parameter')
    $text=[IO.File]::ReadAllText($file)
    Check-Namespace ($text.Contains('Get-IsolatedTestPaths -ToolsRoot $PSScriptRoot -Edition $Edition -TestNamespace $TestNamespace')) ($name+' shared exact resolver')
    Check-Namespace (!$text.Contains('Remove-Item') -and !$text.Contains('Move-Item')) ($name+' no old state deletion/rename')
}
foreach($name in @('isolated-test-paths.ps1','test-isolated-namespace.ps1')){
    $parseTokens=$null;$parseErrors=$null
    [void][Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot $name),[ref]$parseTokens,[ref]$parseErrors)
    Check-Namespace ($parseErrors.Count -eq 0) ($name+' parses')
}
$ahk=@('navigate-host.ahk','navigate-test-character.ahk','scroll-test-slots.ahk','navigate-join.ahk')
foreach($name in $ahk){
    $text=[IO.File]::ReadAllText((Join-Path $PSScriptRoot $name))
    Check-Namespace ($text.Contains('StrLen(testNamespace) > 12') -and $text.Contains('(?:[a-z][a-z0-9]*(?:-[a-z0-9]+)*)?\z')) ($name+' strict suffix')
    Check-Namespace ($text.Contains('edition namespaceSuffix "\STONKS-9800.exe"')) ($name+' exact namespace path')
    foreach($guard in @('WinGetPID(win)','WinGetClass(win)','WinGetProcessPath(win)','WinActive(win)')){
        Check-Namespace ($text.Contains($guard)) ($name+' retains '+$guard)
    }
}
foreach($name in @('close-isolated-test.ps1','invoke-game-input.ps1')){
    $text=[IO.File]::ReadAllText((Join-Path $PSScriptRoot $name))
    Check-Namespace ($text.Contains('$env:STONKS_DEV_TEST_EDITION=$Edition.ToLowerInvariant()')) 'Bind child AHK edition'
    Check-Namespace ($text.Contains('$env:STONKS_DEV_TEST_NAMESPACE=$previousNamespace')) 'Restore parent namespace'
}
$start=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'start-isolated-test.ps1'))
& {
    $source=Get-IsolatedTestPaths -ToolsRoot $PSScriptRoot -Edition Steam -TestNamespace worldsave
    $root=Get-IsolatedProfileRoot -Paths $source -ProfileName player
    $hash='A'*64
    $profile=[pscustomobject]@{schema=1;edition='Steam';testNamespace='worldsave';executable=$source.Executable;executableSha256=$hash;localAppData=(Join-Path $root 'l');appData=(Join-Path $root 'r')}
    $roots=Assert-IsolatedNativeProfileManifest -ProfilePaths $source -Manifest $profile -ProfileName player -RegisteredImageHash $hash
    Check-Namespace ($roots.Root -ceq $root) 'Equivalent runner retains registered private root'
    Must-RejectNamespace {Assert-IsolatedNativeProfileManifest -ProfilePaths $source -Manifest $profile -ProfileName player -RegisteredImageHash ('B'*64)}
    $profile.localAppData+='-other'
    Must-RejectNamespace {Assert-IsolatedNativeProfileManifest -ProfilePaths $source -Manifest $profile -ProfileName player -RegisteredImageHash $hash}
    $profile.localAppData=Join-Path $root 'l';$profile.executable=$wave2.Executable
    Must-RejectNamespace {Assert-IsolatedNativeProfileManifest -ProfilePaths $source -Manifest $profile -ProfileName player -RegisteredImageHash $hash}
    $profile.executable=$source.Executable;$profile.edition='GOG'
    Must-RejectNamespace {Assert-IsolatedNativeProfileManifest -ProfilePaths $source -Manifest $profile -ProfileName player -RegisteredImageHash $hash}
    Check-Namespace ($start.Contains('ProfileSourceNamespace') -and $start.Contains('native-local-profile-reuse.enabled')) 'Explicit opt-in required for different runner source'
}
Check-Namespace ($start.Contains('if($TestNamespace -and !$NativeProfile)')) 'Fresh explicit namespaced profile required'
Check-Namespace ($start.Contains('Assert-IsolatedNativeProfileManifest') -and $start.Contains('-RegisteredImageHash $registeredImageHash')) 'Profile executable hash retained'
$prepare=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'prepare-isolated-test.ps1'))
Check-Namespace ($prepare.Contains('if(Test-Path -LiteralPath $testRoot){throw')) 'Existing clone not overwritten'
Check-Namespace ($prepare.Contains('executableSha256=') -and $prepare.Contains('testNamespace=$TestNamespace')) 'Fresh preparation manifest binds exe/namespace'
$profile=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'prepare-native-profile.ps1'))
Check-Namespace ($profile.Contains('if (Test-Path -LiteralPath $profileRoot) { throw')) 'Existing profile not reused'
Check-Namespace ($profile.Contains('$exePath -ine $paths.Executable')) 'Namespaced profile exact clone executable'
Write-Output ('PASS '+$script:namespaceChecks+' pure namespace/path/manifest/PowerShell-parser/AHK-source guards; no clone or runtime operations')
