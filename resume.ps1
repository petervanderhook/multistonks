$ErrorActionPreference = 'Stop'
$project = $PSScriptRoot
if (!(Test-Path -LiteralPath (Join-Path $project '.git'))) {
    throw 'Open this script from your cloned MultiStonks repository.'
}

$sessionId = '01a24788-476a-73a0-a89a-20597ba9b425'
$sessionDirectory = Join-Path $env:USERPROFILE '.codex\sessions\2026\12\05'
$sessionFiles = @(Get-ChildItem -LiteralPath $sessionDirectory -Filter "*$sessionId*.jsonl" -File -ErrorAction SilentlyContinue)
$private = Join-Path (Split-Path -Parent $project) ((Split-Path -Leaf $project) + '-private')
$handoff = Join-Path $private 'tools\native-bridge\VM_HANDOFF.md'

$codexBin = $env:CODEX_INSTALL_DIR
if (!$codexBin) { $codexBin = Join-Path $env:LOCALAPPDATA 'Programs\OpenAI\Codex\bin' }
$codexExe = Join-Path $codexBin 'codex.exe'
$tempRoot = (Resolve-Path -LiteralPath ([IO.Path]::GetTempPath())).ProviderPath.TrimEnd('\')
$scratch = Join-Path $tempRoot ('multistonks-resume-' + [guid]::NewGuid().ToString('N'))
[void](New-Item -ItemType Directory -Path $scratch)

try {
    if ($sessionFiles.Count -lt 2 -or !(Test-Path -LiteralPath $handoff)) {
        $archive = Get-ChildItem -LiteralPath (Join-Path $env:USERPROFILE 'Downloads') -Filter 'multistonks-pc-migration-2026-12-06*.zip' -File -ErrorAction SilentlyContinue |
            Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if (!$archive) {
            Add-Type -AssemblyName System.Windows.Forms
            $picker = New-Object Windows.Forms.OpenFileDialog
            try {
                $picker.Title = 'Choose the MultiStonks migration ZIP'
                $picker.Filter = 'ZIP archive (*.zip)|*.zip'
                if ($picker.ShowDialog() -ne 'OK') { throw 'Select the migration ZIP to restore the chat.' }
                $archive = Get-Item -LiteralPath $picker.FileName
            } finally {
                $picker.Dispose()
            }
        }
        Write-Host 'Checking the downloaded migration ZIP.'
        $expectedHash = 'B8EA922AB2E67F9AF24715FEED77CCB429DB1D5D26F2A7F6BEDFD43348078A03'
        if ((Get-FileHash -LiteralPath $archive.FullName -Algorithm SHA256).Hash -ne $expectedHash) {
            throw 'The ZIP does not match the MultiStonks migration download.'
        }
        $expanded = Join-Path $scratch 'migration'
        Write-Host 'Restoring the saved chat and private handoff.'
        Expand-Archive -LiteralPath $archive.FullName -DestinationPath $expanded
        & (Join-Path $expanded 'Restore-MultiStonks.ps1') -ProjectPath $project -RestoreOnly
    }

    if (!(Test-Path -LiteralPath $codexExe -PathType Leaf)) {
        Write-Host 'Installing the standalone Codex CLI.'
        $installer = Join-Path $scratch 'openai-codex-install.ps1'
        Invoke-WebRequest -UseBasicParsing -Uri 'https://chatgpt.com/codex/install.ps1' -OutFile $installer
        $env:CODEX_NON_INTERACTIVE = '1'
        & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $installer
        if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $codexExe -PathType Leaf)) {
            throw 'The standalone Codex installation did not complete.'
        }
    }
} finally {
    $resolved = (Resolve-Path -LiteralPath $scratch).ProviderPath
    if ($resolved.StartsWith($tempRoot + '\multistonks-resume-', [StringComparison]::OrdinalIgnoreCase)) {
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}

Write-Host 'Opening the saved MultiStonks chat. Type /app in Codex to open it in the desktop app.'
& $codexExe resume --no-daemon --cd $project $sessionId
exit $LASTEXITCODE
