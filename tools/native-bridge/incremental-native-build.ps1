# Cache object files using MSVC dependency reports for each translation unit.
Set-StrictMode -Version Latest
if(!('MultiStonksBuildCache.InputHash' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.Security.Cryptography;
namespace MultiStonksBuildCache {
 public static class InputHash {
  public static string FileHash(string path) {
   using(var stream=File.OpenRead(path)) return Convert.ToHexString(SHA256.HashData(stream));
  }
 }
}
'@
}

function Get-NativeBuildHash([string]$Path) {
    if(!(Test-Path -LiteralPath $Path -PathType Leaf)) {throw 'Incremental build: an input file is unavailable.'}
    return [MultiStonksBuildCache.InputHash]::FileHash($Path)
}
function Get-NativeBuildTextHash([string]$Text) {
    return [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData([Text.Encoding]::UTF8.GetBytes($Text)))
}
function Invoke-NativeBuildBatch([string]$Path,[string]$Body) {
    [IO.File]::WriteAllText($Path,$Body,[Text.Encoding]::ASCII)
    & $env:ComSpec /d /c $Path | Out-Host
    if($LASTEXITCODE -ne 0) {throw "Incremental native build command failed ($LASTEXITCODE)."}
}
function Read-NativeBuildDependencyReport([string]$Path,[string]$Source) {
    $document=Get-Content -LiteralPath $Path -Raw | ConvertFrom-Json -Depth 30
    if($document.Version -cne '1.2') {throw 'Incremental build: unsupported dependency metadata version.'}
    $data=$document.Data
    if($data.Source -isnot [string] -or ![IO.Path]::IsPathFullyQualified($data.Source) -or ![IO.Path]::GetFullPath($data.Source).Equals($Source,[StringComparison]::OrdinalIgnoreCase)) {throw 'Incremental build: dependency source mismatch.'}
    if($data.Includes -isnot [array] -or $data.ImportedModules -isnot [array] -or $data.ImportedHeaderUnits -isnot [array] -or $data.ImportedModules.Count -or $data.ImportedHeaderUnits.Count -or ($data.PSObject.Properties.Name -contains 'ProvidedModule' -and $data.ProvidedModule -cne '')) {throw 'Incremental build: invalid/module dependency metadata.'}
    $paths=[Collections.Generic.SortedSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    foreach($file in $data.Includes) {if($file -isnot [string] -or ![IO.Path]::IsPathFullyQualified($file) -or $file.Contains([char]0)) {throw 'Incremental build: invalid dependency path.'};[void]$paths.Add([IO.Path]::GetFullPath($file))}
    return @($paths)
}
function Add-NativeBuildPin([string]$Path,$Pins) {
    $key=[IO.Path]::GetFullPath($Path)
    if(!$Pins.ContainsKey($key)) {
        $stream=[IO.File]::Open($key,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
        try {$hash=[Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($stream));$Pins.Add($key,[pscustomobject]@{Stream=$stream;Hash=$hash})}catch{$stream.Dispose();throw}
    }
    return $Pins[$key].Hash
}
function Invoke-IncrementalNativeBuild {
    [CmdletBinding()]
    param([Parameter(Mandatory)][string]$Prefix,
          [Parameter(Mandatory)][string[]]$Flags,
          [Parameter(Mandatory)][string[]]$Sources,
          [Parameter(Mandatory)][string[]]$LinkArguments,
          [Parameter(Mandatory)][string]$BuildRoot,
          [Parameter(Mandatory)][string[]]$FingerprintRoots)
    $ErrorActionPreference='Stop'
    foreach($name in @('CL','_CL_','LINK','_LINK_')) {
        if([Environment]::GetEnvironmentVariable($name)) {throw 'Incremental build: compiler/linker environment overrides require the full build.'}
    }
    $build=[IO.Path]::GetFullPath($BuildRoot)
    $cache=Join-Path $build 'incremental-native'
    $objects=Join-Path $cache 'objects'
    $reports=Join-Path $cache 'dependencies'
    New-Item -ItemType Directory -Path $objects,$reports -Force | Out-Null
    $lock=$null;$pins=[Collections.Generic.Dictionary[string,object]]::new([StringComparer]::OrdinalIgnoreCase)
    try {
        $lock=[IO.File]::Open((Join-Path $cache 'cache.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
        $names=[Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
        foreach($source in $sources) {
            if(!$names.Add([IO.Path]::GetFileNameWithoutExtension($source))) {throw 'Incremental build: source object basenames must be unique.'}
        }
        if(!($flags -contains '/LD') -or ($flags | Where-Object {$_ -match '(?i)^/(sourceDependencies|FI|Yc|Yu|Fp|GL|LTCG|Z7|Zi)'})) {
            throw 'Incremental build: unsupported compiler mode; use the full build.'
        }
        $work=Join-Path $cache ('invocation-'+[Guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $work -Force | Out-Null
        $probe=$prefix+@"
where cl.exe > "$work\compiler.txt"
if errorlevel 1 exit /b %errorlevel%
where link.exe > "$work\linker.txt"
if errorlevel 1 exit /b %errorlevel%
set INCLUDE > "$work\include.txt"
if errorlevel 1 exit /b %errorlevel%
set LIB > "$work\lib.txt"
exit /b %errorlevel%
"@
        Invoke-NativeBuildBatch (Join-Path $work 'probe.cmd') $probe
        $compiler=(Get-Content -LiteralPath (Join-Path $work 'compiler.txt') -TotalCount 1).Trim()
        $linker=(Get-Content -LiteralPath (Join-Path $work 'linker.txt') -TotalCount 1).Trim()
        $includeLine=[IO.File]::ReadAllText((Join-Path $work 'include.txt')).Trim()
        $libLine=[IO.File]::ReadAllText((Join-Path $work 'lib.txt')).Trim()
        if(!$includeLine.StartsWith('INCLUDE=',[StringComparison]::OrdinalIgnoreCase)) {throw 'Incremental build: missing compiler include environment.'}
        $roots=[Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
        foreach($root in @($FingerprintRoots)+@($includeLine.Substring(8) -split ';')) {
            if($root) {[void]$roots.Add([IO.Path]::GetFullPath($root))}
        }
        foreach($flag in $flags) {if($flag -match '(?i)^/I(.+)$') {[void]$roots.Add([IO.Path]::GetFullPath($Matches[1]))}}
        foreach($source in $sources) {
            $covered=$false
            foreach($root in $roots) {if($source.StartsWith($root.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)) {$covered=$true;break}}
            if(!$covered) {throw 'Incremental build: source lies outside the header fingerprint roots.'}
        }
        $toolInputs=@($compiler,$linker,(Join-Path (Split-Path $compiler) 'c1.dll'),(Join-Path (Split-Path $compiler) 'c1xx.dll'),(Join-Path (Split-Path $compiler) 'c2.dll'))
        $toolHashes=foreach($file in $toolInputs) {$file+'|'+(Get-NativeBuildHash $file)}
        # Preserve compile flag order, but exclude the source list and linker
        # output/library options: every CURRENT object is always linked below.
        $config=Get-NativeBuildTextHash (([ordered]@{prefix=$prefix;flags=$flags;include=$includeLine;lib=$libLine;tools=@($toolHashes);helper=Get-NativeBuildHash $PSCommandPath} | ConvertTo-Json -Depth 8 -Compress))
        $manifestPath=Join-Path $cache 'manifest.json';$previous=$null
        try {if(Test-Path -LiteralPath $manifestPath) {$previous=Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json -Depth 20}} catch {$previous=$null}
        $inputs=@{};$prior=@{};$reused=@{}
        try {if($previous.schema -eq 2 -and $previous.configuration -ceq $config){foreach($entry in $previous.sources){if($prior.ContainsKey($entry.source)){throw 'duplicate source metadata'};$prior[$entry.source]=$entry}}}catch{$prior=@{}}
        $changed=@(foreach($source in $sources) {
            $inputs[$source]=Add-NativeBuildPin $source $pins;$reuse=$false
            try {if($prior.ContainsKey($source)) {
                $entry=$prior[$source];$expectedObject=Join-Path $objects ([IO.Path]::GetFileNameWithoutExtension($source)+'.obj');$expectedReport=Join-Path $reports ([IO.Path]::GetFileNameWithoutExtension($source)+'.json')
                $reuse=$entry.source -ceq $source -and $entry.sourceHash -ceq $inputs[$source] -and $entry.object -ceq $expectedObject -and $entry.report -ceq $expectedReport -and $entry.objectHash -ceq (Get-NativeBuildHash $entry.object) -and $entry.reportHash -ceq (Get-NativeBuildHash $entry.report)
                if($reuse){$actual=@(Read-NativeBuildDependencyReport $entry.report $source);$reuse=$actual.Count -eq @($entry.dependencies).Count;for($i=0;$reuse -and $i -lt $actual.Count;$i++){$d=$entry.dependencies[$i];$reuse=$d.path.Equals($actual[$i],[StringComparison]::OrdinalIgnoreCase) -and $d.hash -ceq (Add-NativeBuildPin $d.path $pins)}}
            }}catch{$reuse=$false}
            if($reuse){$reused[$source]=$entry}else{$source}
        })
        $staged=Join-Path $work 'objects';$dependencies=Join-Path $work 'dependencies'
        New-Item -ItemType Directory -Path $staged,$dependencies -Force | Out-Null
        Write-Host ("Incremental native build: compile {0}/{1} sources; reuse {2}." -f $changed.Count,$sources.Count,($sources.Count-$changed.Count))
        if($changed.Count) {
            $compileFlags=@($flags | Where-Object {$_ -ine '/LD'})
            # Discover NEW inputs before object generation; pin only those
            # actual transitive headers against concurrent writes, then verify
            # the real compilation emits the identical dependency set.
            $scan=Join-Path $work 'scan';New-Item -ItemType Directory -Path $scan -Force | Out-Null
            $command = $compileFlags + '/Zs' + '/sourceDependencies' + ($scan+'\') + $changed
            Invoke-NativeCompiler (Join-Path $work 'scan.cmd') $prefix $command
            $scanned=@{}
            foreach($file in Get-ChildItem -LiteralPath $scan -File -Filter '*.json'){$data=(Get-Content -LiteralPath $file.FullName -Raw | ConvertFrom-Json -Depth 30).Data;$key=[IO.Path]::GetFullPath($data.Source);if($key -notin $changed -or $scanned.ContainsKey($key)){throw 'Incremental build: unexpected scan report.'};$scanned[$key]=@(Read-NativeBuildDependencyReport $file.FullName $key);foreach($path in $scanned[$key]){[void](Add-NativeBuildPin $path $pins)}}
            if($scanned.Count -ne $changed.Count){throw 'Incremental build: missing scan report.'}
            $command = $compileFlags + '/c' + '/sourceDependencies' + ($dependencies+'\') + ('/Fo'+$staged+'\') + $changed
            Invoke-NativeCompiler (Join-Path $work 'compile.cmd') $prefix $command
        }
        $resolved=@{}
        foreach($file in Get-ChildItem -LiteralPath $dependencies -File -Filter '*.json') {
            $data=(Get-Content -LiteralPath $file.FullName -Raw | ConvertFrom-Json -Depth 30).Data
            $key=[IO.Path]::GetFullPath($data.Source)
            if($key -notin $changed -or $resolved.ContainsKey($key)) {throw 'Incremental build: unexpected compiler dependency report.'}
            $actual=@(Read-NativeBuildDependencyReport $file.FullName $key);if($actual.Count -ne $scanned[$key].Count){throw 'Incremental build: dependency set changed after scan.'};for($i=0;$i -lt $actual.Count;$i++){if(!$actual[$i].Equals($scanned[$key][$i],[StringComparison]::OrdinalIgnoreCase)){throw 'Incremental build: dependency resolution changed after scan.'}}
            $resolved[$key]=[pscustomobject]@{report=$file.FullName;dependencies=@($actual | ForEach-Object {[ordered]@{path=$_;hash=Add-NativeBuildPin $_ $pins}})}
        }
        foreach($source in $changed) {if(!$resolved.ContainsKey($source)) {throw 'Incremental build: missing compiler dependency report.'}}
        $linkObjects=@(foreach($source in $sources) {
            $directory=if($source -in $changed) {$staged} else {$objects}
            $object=Join-Path $directory ([IO.Path]::GetFileNameWithoutExtension($source)+'.obj')
            [void](Get-NativeBuildHash $object);$object
        })
        $command = $flags + $linkObjects + '/link' + $linkArguments
        Invoke-NativeCompiler (Join-Path $work 'link.cmd') $prefix $command
        foreach($pin in $pins.GetEnumerator()){if((Get-NativeBuildHash $pin.Key) -cne $pin.Value.Hash){throw 'Incremental build: input changed during the build; cache not committed.'}}
        foreach($entry in $reused.Values){if((Get-NativeBuildHash $entry.object) -cne $entry.objectHash -or (Get-NativeBuildHash $entry.report) -cne $entry.reportHash){throw 'Incremental build: reused artifact changed during the build; cache not committed.'}}
        $entries=@(foreach($source in $sources) {
            $object=Join-Path $objects ([IO.Path]::GetFileNameWithoutExtension($source)+'.obj')
            $report=Join-Path $reports ([IO.Path]::GetFileNameWithoutExtension($source)+'.json')
            if($source -in $changed) {[IO.File]::Move((Join-Path $staged ([IO.Path]::GetFileName($object))),$object,$true);[IO.File]::Move($resolved[$source].report,$report,$true);$deps=$resolved[$source].dependencies} else {$deps=$reused[$source].dependencies}
            foreach($dependency in $deps) {if((Get-NativeBuildHash $dependency.path) -cne $dependency.hash) {throw 'Incremental build: resolved dependency changed during the build; cache not committed.'}}
            [ordered]@{source=$source;sourceHash=$inputs[$source];object=$object;objectHash=Get-NativeBuildHash $object;report=$report;reportHash=Get-NativeBuildHash $report;dependencies=@($deps)}
        })
        $manifest=[ordered]@{schema=2;configuration=$config;sources=$entries}
        $temporary=Join-Path $cache ('manifest-'+[Guid]::NewGuid().ToString('N')+'.tmp')
        [IO.File]::WriteAllText($temporary,($manifest | ConvertTo-Json -Depth 20),[Text.Encoding]::UTF8)
        [IO.File]::Move($temporary,$manifestPath,$true)
        return [pscustomobject]@{Compiled=$changed.Count;Reused=$sources.Count-$changed.Count;Manifest=$manifestPath}
    } finally {foreach($pin in $pins.Values){$pin.Stream.Dispose()};if($lock) {$lock.Dispose()}}
}
