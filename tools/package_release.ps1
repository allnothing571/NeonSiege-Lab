<#
.SYNOPSIS
    Stages and zips the Neon Siege Windows x64 public test release.

.DESCRIPTION
    Owner-run only. This script never builds, installs, runs, uploads or
    publishes anything. It:
      1. checks the frozen Release executable (size and SHA-256);
      2. checks the accepted distribution-test ZIP (size and SHA-256) and
         compares the 27 runtime assets byte-for-byte against it;
      3. copies an explicit allowlist of files into a NEW staging folder
         under out\release-staging\;
      4. writes MANIFEST-SHA256.txt covering every payload file except itself;
      5. writes a NEW ZIP under out\releases\ and re-reads it to verify that
         every payload file (including .itch.toml) is present and intact;
      6. prints the ZIP path, size and SHA-256.
    Existing files and folders are never deleted or overwritten. Any check
    failure stops the script with a non-zero exit code; partial staging output
    is left in place for inspection.

    A successful run is technical evidence only. It is not legal clearance and
    not approval to publish.

.PARAMETER BuildLabel
    Owner-chosen label used in the output names, e.g. "public-test-1".
    Letters, digits, '.', '_' and '-' only. Labels that read as "1.0" are
    rejected. The label does not change the game's RogueliteContentVersion.

.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File tools\package_release.ps1 -BuildLabel public-test-1
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$BuildLabel
)

Set-StrictMode -Version 3.0
$ErrorActionPreference = 'Stop'

# --- Frozen inputs -----------------------------------------------------------

$ExpectedExeSize   = 3035136
$ExpectedExeSha256 = '95214D5C80AA4AD0A1C7E55D79D59CEBA6CB8055DC3387B24C3CF1F47D0710AF'
$ExpectedZipSize   = 17960812
$ExpectedZipSha256 = 'D26D6CD34702836BA3F159014A9714C324F8D669B9FB9F020902E59BE09879FA'

# 13 textures + 14 audio files, archive-style paths.
$RuntimeAssets = @(
    'assets/textures/entities/enemy_boss.png',
    'assets/textures/entities/enemy_chaser.png',
    'assets/textures/entities/enemy_lancer.png',
    'assets/textures/entities/enemy_shooter.png',
    'assets/textures/entities/player.png',
    'assets/textures/maps/broken_district/background.png',
    'assets/textures/maps/broken_district/obstacle.png',
    'assets/textures/maps/crossfire/background.png',
    'assets/textures/maps/crossfire/obstacle.png',
    'assets/textures/maps/split_corridors/background.png',
    'assets/textures/maps/split_corridors/obstacle.png',
    'assets/textures/projectiles/enemy.png',
    'assets/textures/projectiles/player.png',
    'assets/audio/combat/enemy_died.wav',
    'assets/audio/combat/enemy_shot.wav',
    'assets/audio/combat/player_damaged.wav',
    'assets/audio/combat/player_shot.wav',
    'assets/audio/combat/projectile_hit.wav',
    'assets/audio/combat/reload_complete.wav',
    'assets/audio/combat/reload_start.wav',
    'assets/audio/system/game_over.wav',
    'assets/audio/system/upgrade_selected.wav',
    'assets/audio/system/victory.wav',
    'assets/audio/system/wave_start.wav',
    'assets/audio/ui/back.wav',
    'assets/audio/ui/confirm.wav',
    'assets/audio/ui/select.wav'
)

# Asset documentation: approved updates since the accepted ZIP are allowed.
$AssetDocs = @(
    'assets/ASSET_SOURCES.md',
    'assets/README.md'
)

$ManifestName = 'MANIFEST-SHA256.txt'
$DisallowedExtensions = @(
    '.log', '.err', '.pdb', '.ilk', '.lib', '.obj', '.exp', '.idb',
    '.c', '.cc', '.cpp', '.h', '.hpp', '.py', '.ps1', '.cmake', '.sln',
    '.vcxproj', '.user', '.dll', '.zip', '.sav'
)

# --- Helpers -----------------------------------------------------------------

function Fail([string]$Message) {
    throw "PACKAGING FAILED: $Message"
}

function Get-StreamSha256([System.IO.Stream]$Stream) {
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        return ([System.BitConverter]::ToString($sha.ComputeHash($Stream))).Replace('-', '')
    } finally {
        $sha.Dispose()
    }
}

function Get-FileSha256([string]$Path) {
    $stream = [System.IO.File]::OpenRead($Path)
    try { return Get-StreamSha256 $stream } finally { $stream.Dispose() }
}

function Get-EntrySha256([System.IO.Compression.ZipArchiveEntry]$Entry) {
    $stream = $Entry.Open()
    try { return Get-StreamSha256 $stream } finally { $stream.Dispose() }
}

function ConvertTo-ArchivePath([string]$Name) {
    return $Name.Replace('\', '/')
}

function ConvertTo-LocalPath([string]$Root, [string]$ArchivePath) {
    return Join-Path $Root ($ArchivePath.Replace('/', [System.IO.Path]::DirectorySeparatorChar))
}

function Get-ZipFileEntries([System.IO.Compression.ZipArchive]$Archive) {
    # Map of normalised path -> entry, files only. Duplicates are a failure.
    $map = @{}
    foreach ($entry in $Archive.Entries) {
        $name = ConvertTo-ArchivePath $entry.FullName
        if ($name.EndsWith('/')) { continue }
        if ($map.ContainsKey($name)) { Fail "duplicate archive entry '$name'" }
        $map[$name] = $entry
    }
    return $map
}

# --- Run ---------------------------------------------------------------------

try {
    if ($BuildLabel -notmatch '^[A-Za-z0-9][A-Za-z0-9._-]{0,47}$') {
        Fail "BuildLabel '$BuildLabel' must be 1-48 characters of letters, digits, '.', '_' or '-'."
    }
    if ($BuildLabel -match '(^|[^0-9])1\.0($|[^0-9])') {
        Fail "BuildLabel '$BuildLabel' reads as a 1.0 release; use a test label instead."
    }

    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem

    # Independent of the current directory: the project root is tools\..
    $Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
    $ExePath    = Join-Path $Root 'out\build\x64-Publish\Release\NeonSiege.exe'
    $AcceptedZip = Join-Path $Root 'out\distribution-tests\NeonSiege-v2-test-20261014-174333-649.zip'
    $ReleaseDir = Join-Path $Root 'release'

    Write-Host "Project root: $Root"

    # 1. Frozen executable.
    if (-not (Test-Path -LiteralPath $ExePath -PathType Leaf)) { Fail "executable not found: $ExePath" }
    $exeSize = (Get-Item -LiteralPath $ExePath).Length
    if ($exeSize -ne $ExpectedExeSize) { Fail "executable size $exeSize differs from frozen $ExpectedExeSize" }
    $exeHash = Get-FileSha256 $ExePath
    if ($exeHash -ne $ExpectedExeSha256) { Fail "executable SHA-256 $exeHash differs from frozen $ExpectedExeSha256" }
    Write-Host "OK executable matches frozen baseline."

    # 2. Accepted ZIP and runtime assets.
    if (-not (Test-Path -LiteralPath $AcceptedZip -PathType Leaf)) { Fail "accepted ZIP not found: $AcceptedZip" }
    $zipSize = (Get-Item -LiteralPath $AcceptedZip).Length
    if ($zipSize -ne $ExpectedZipSize) { Fail "accepted ZIP size $zipSize differs from $ExpectedZipSize" }
    $zipHash = Get-FileSha256 $AcceptedZip
    if ($zipHash -ne $ExpectedZipSha256) { Fail "accepted ZIP SHA-256 $zipHash differs from $ExpectedZipSha256" }

    $accepted = [System.IO.Compression.ZipFile]::OpenRead($AcceptedZip)
    try {
        $acceptedEntries = Get-ZipFileEntries $accepted
        $acceptedRuntime = @($acceptedEntries.Keys | Where-Object {
            $_.StartsWith('assets/') -and -not $_.EndsWith('.md')
        })
        if ($acceptedRuntime.Count -ne $RuntimeAssets.Count) {
            Fail "accepted ZIP holds $($acceptedRuntime.Count) runtime assets; expected $($RuntimeAssets.Count)"
        }
        foreach ($asset in $RuntimeAssets) {
            if (-not $acceptedEntries.ContainsKey($asset)) { Fail "accepted ZIP lacks '$asset'" }
            $local = ConvertTo-LocalPath $Root $asset
            if (-not (Test-Path -LiteralPath $local -PathType Leaf)) { Fail "runtime asset missing on disk: $asset" }
            $entry = $acceptedEntries[$asset]
            if ((Get-Item -LiteralPath $local).Length -ne $entry.Length) { Fail "runtime asset size differs from accepted ZIP: $asset" }
            if ((Get-FileSha256 $local) -ne (Get-EntrySha256 $entry)) { Fail "runtime asset bytes differ from accepted ZIP: $asset" }
        }
        foreach ($doc in $AssetDocs) {
            $local = ConvertTo-LocalPath $Root $doc
            if (-not (Test-Path -LiteralPath $local -PathType Leaf)) { Fail "asset document missing on disk: $doc" }
            $state = 'not in accepted ZIP'
            if ($acceptedEntries.ContainsKey($doc)) {
                $state = 'unchanged'
                if ((Get-FileSha256 $local) -ne (Get-EntrySha256 $acceptedEntries[$doc])) { $state = 'updated (approved)' }
            }
            Write-Host "   $doc : $state"
        }
    } finally {
        $accepted.Dispose()
    }
    Write-Host "OK $($RuntimeAssets.Count) runtime assets match the accepted ZIP byte-for-byte."

    # 3. Explicit allowlist: archive path -> source path.
    $Payload = [ordered]@{}
    $Payload['NeonSiege.exe']           = $ExePath
    $Payload['Start-v2.cmd']            = Join-Path $ReleaseDir 'Start-v2.cmd'
    $Payload['README.txt']              = Join-Path $ReleaseDir 'README.txt'
    $Payload['THIRD_PARTY_NOTICES.txt'] = Join-Path $ReleaseDir 'THIRD_PARTY_NOTICES.txt'
    $Payload['.itch.toml']              = Join-Path $ReleaseDir '.itch.toml'
    foreach ($p in ($RuntimeAssets + $AssetDocs)) { $Payload[$p] = ConvertTo-LocalPath $Root $p }

    foreach ($name in $Payload.Keys) {
        $src = $Payload[$name]
        if (-not (Test-Path -LiteralPath $src -PathType Leaf)) { Fail "payload source missing: $src" }
        if ((Get-Item -LiteralPath $src).Length -le 0) { Fail "payload source is empty: $src" }
        $ext = [System.IO.Path]::GetExtension($name).ToLowerInvariant()
        if ($name -ne 'NeonSiege.exe' -and $DisallowedExtensions -contains $ext) { Fail "disallowed file type in payload: $name" }
    }

    $toml = [System.IO.File]::ReadAllText($Payload['.itch.toml'])
    foreach ($needle in @('[[actions]]', 'name = "play"', 'path = "NeonSiege.exe"',
                          'args = ["--roguelite-content-version=2"]', 'platform = "windows"')) {
        if (-not $toml.Contains($needle)) { Fail ".itch.toml lacks expected line: $needle" }
    }
    $cmd = [System.IO.File]::ReadAllText($Payload['Start-v2.cmd'])
    if (-not $cmd.Contains('NeonSiege.exe" --roguelite-content-version=2')) { Fail 'Start-v2.cmd does not launch content version 2' }

    # 4. New staging folder and ZIP path; never reuse existing ones.
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
    $baseName   = "NeonSiege-$BuildLabel-windows-x64-$stamp"
    $StagingDir = Join-Path $Root "out\release-staging\$baseName"
    $ZipDir     = Join-Path $Root 'out\releases'
    $ZipPath    = Join-Path $ZipDir "$baseName.zip"
    if (Test-Path -LiteralPath $StagingDir) { Fail "staging folder already exists: $StagingDir" }
    if (Test-Path -LiteralPath $ZipPath) { Fail "archive already exists: $ZipPath" }

    New-Item -ItemType Directory -Path $StagingDir | Out-Null
    if (-not (Test-Path -LiteralPath $ZipDir)) { New-Item -ItemType Directory -Path $ZipDir | Out-Null }

    $Hashes = @{}
    foreach ($name in $Payload.Keys) {
        $dst = ConvertTo-LocalPath $StagingDir $name
        $dstDir = Split-Path -Parent $dst
        if (-not (Test-Path -LiteralPath $dstDir)) { New-Item -ItemType Directory -Path $dstDir | Out-Null }
        [System.IO.File]::Copy($Payload[$name], $dst, $false)
        $srcHash = Get-FileSha256 $Payload[$name]
        $dstHash = Get-FileSha256 $dst
        if ($srcHash -ne $dstHash) { Fail "staged copy differs from source: $name" }
        $Hashes[$name] = $dstHash
    }
    if ($Hashes['NeonSiege.exe'] -ne $ExpectedExeSha256) { Fail 'staged executable hash changed' }

    # 5. Manifest (excludes itself), sorted ordinally, "<sha256>  <path>" per line.
    $names = [string[]]@($Payload.Keys)
    [System.Array]::Sort($names, [System.StringComparer]::Ordinal)
    $manifestLines = foreach ($name in $names) { "$($Hashes[$name])  $name" }
    $ManifestPath = Join-Path $StagingDir $ManifestName
    if (Test-Path -LiteralPath $ManifestPath) { Fail "manifest already exists: $ManifestPath" }
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText($ManifestPath, (($manifestLines -join "`r`n") + "`r`n"), $utf8NoBom)

    # 6. Create the archive (CreateNew refuses to overwrite), forward-slash entries.
    $archiveNames = [string[]]($names + $ManifestName)
    $fs = New-Object System.IO.FileStream($ZipPath, [System.IO.FileMode]::CreateNew, [System.IO.FileAccess]::Write)
    try {
        $zip = New-Object System.IO.Compression.ZipArchive($fs, [System.IO.Compression.ZipArchiveMode]::Create, $true)
        try {
            foreach ($name in $archiveNames) {
                $entry = $zip.CreateEntry($name, [System.IO.Compression.CompressionLevel]::Optimal)
                $in = [System.IO.File]::OpenRead((ConvertTo-LocalPath $StagingDir $name))
                try {
                    $out = $entry.Open()
                    try { $in.CopyTo($out) } finally { $out.Dispose() }
                } finally {
                    $in.Dispose()
                }
            }
        } finally {
            $zip.Dispose()
        }
    } finally {
        $fs.Dispose()
    }

    # 7. Verify the archive contents exactly.
    $Hashes[$ManifestName] = Get-FileSha256 $ManifestPath
    $check = [System.IO.Compression.ZipFile]::OpenRead($ZipPath)
    try {
        $entries = Get-ZipFileEntries $check
        foreach ($raw in $check.Entries) {
            if ($raw.FullName.Contains('\')) { Fail "archive entry uses a backslash: $($raw.FullName)" }
        }
        if ($entries.Count -ne $archiveNames.Count) {
            Fail "archive holds $($entries.Count) files; expected $($archiveNames.Count)"
        }
        foreach ($name in $archiveNames) {
            if (-not $entries.ContainsKey($name)) { Fail "archive lacks '$name'" }
            if ((Get-EntrySha256 $entries[$name]) -ne $Hashes[$name]) { Fail "archive entry differs from staged file: $name" }
        }
        if (-not $entries.ContainsKey('.itch.toml')) { Fail 'archive lacks .itch.toml at its root' }
    } finally {
        $check.Dispose()
    }

    $finalSize = (Get-Item -LiteralPath $ZipPath).Length
    $finalHash = Get-FileSha256 $ZipPath
    Write-Host ''
    Write-Host "OK archive verified: $($archiveNames.Count) files ($($names.Count) payload files + $ManifestName)."
    Write-Host "Staging : $StagingDir"
    Write-Host "Archive : $ZipPath"
    Write-Host "Size    : $finalSize bytes"
    Write-Host "SHA-256 : $finalHash"
    Write-Host ''
    Write-Host 'Technical packaging evidence only: itch.io client validation, rights confirmations and publication approval remain separate steps.'
    exit 0
} catch {
    Write-Host ''
    Write-Host $_.Exception.Message -ForegroundColor Red
    Write-Host 'No files were deleted. Any partial staging or archive output was left in place for inspection.'
    exit 1
}
