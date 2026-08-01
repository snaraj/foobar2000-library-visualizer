# Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
# SPDX-License-Identifier: MIT

[CmdletBinding()]
param(
    [switch] $RefreshArchives,
    [string] $CacheRoot
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repository = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$vendor = Join-Path $repository 'vendor'
$manifestPath = Join-Path $repository 'build-dependencies.lock.json'
$stampFileName = '.build-dependency-stamp.json'

function Resolve-SevenZip {
    foreach ($name in @('7z.exe', '7zz.exe')) {
        $command = Get-Command $name -CommandType Application `
            -ErrorAction SilentlyContinue
        if ($command) {
            return $command.Source
        }
    }

    $programFiles = [Environment]::GetFolderPath(
        [Environment+SpecialFolder]::ProgramFiles)
    $programFilesX86 = [Environment]::GetFolderPath(
        [Environment+SpecialFolder]::ProgramFilesX86)
    $knownPaths = @()
    foreach ($root in @($programFiles, $programFilesX86)) {
        if (-not [string]::IsNullOrWhiteSpace($root)) {
            $knownPaths += Join-Path $root '7-Zip\7z.exe'
        }
    }
    foreach ($path in $knownPaths) {
        if (Test-Path -LiteralPath $path -PathType Leaf) {
            return $path
        }
    }

    throw '7-Zip is required to extract the pinned foobar2000 SDK and WTL ' +
        'archives. Install 7-Zip 19 or newer and rerun the bootstrap.'
}

function Get-FullPath {
    param(
        [Parameter(Mandatory)]
        [string] $Path
    )

    return [System.IO.Path]::GetFullPath($Path)
}

function Test-SameOrChildPath {
    param(
        [Parameter(Mandatory)]
        [string] $Candidate,
        [Parameter(Mandatory)]
        [string] $Parent
    )

    $candidateFull = Get-FullPath -Path $Candidate
    $parentFull = Get-FullPath -Path $Parent
    if ($candidateFull.Equals(
            $parentFull,
            [System.StringComparison]::OrdinalIgnoreCase)) {
        return $true
    }
    $boundary = $parentFull.TrimEnd(
        [System.IO.Path]::DirectorySeparatorChar,
        [System.IO.Path]::AltDirectorySeparatorChar
    ) + [System.IO.Path]::DirectorySeparatorChar
    return $candidateFull.StartsWith(
        $boundary,
        [System.StringComparison]::OrdinalIgnoreCase
    )
}

function Assert-SafeLeafName {
    param(
        [Parameter(Mandatory)]
        [string] $Value,
        [Parameter(Mandatory)]
        [string] $Field
    )

    if ([string]::IsNullOrWhiteSpace($Value) -or
        $Value -in @('.', '..') -or
        $Value.IndexOfAny(
            [char[]]@(
                [System.IO.Path]::DirectorySeparatorChar,
                [System.IO.Path]::AltDirectorySeparatorChar
            )
        ) -ge 0 -or
        [System.IO.Path]::GetFileName($Value) -cne $Value) {
        throw "Unsafe $Field in dependency lock: $Value"
    }
}

function Assert-SafeRelativeFile {
    param(
        [Parameter(Mandatory)]
        [string] $Value,
        [Parameter(Mandatory)]
        [string] $DependencyId
    )

    if ([string]::IsNullOrWhiteSpace($Value) -or
        [System.IO.Path]::IsPathRooted($Value) -or
        $Value.Contains(':')) {
        throw "Unsafe required file for ${DependencyId}: $Value"
    }
    $parts = $Value.Replace(
        [System.IO.Path]::AltDirectorySeparatorChar,
        [System.IO.Path]::DirectorySeparatorChar
    ).Split([System.IO.Path]::DirectorySeparatorChar)
    if ($parts.Count -eq 0 -or
        @($parts | Where-Object {
                [string]::IsNullOrWhiteSpace($_) -or $_ -in @('.', '..')
            }).Count -gt 0) {
        throw "Unsafe required file for ${DependencyId}: $Value"
    }
}

function Get-ManifestData {
    if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) {
        throw "Missing dependency lock manifest: $manifestPath"
    }
    $manifestSha256 = (
        Get-FileHash -LiteralPath $manifestPath -Algorithm SHA256
    ).Hash.ToUpperInvariant()
    try {
        $manifest = Get-Content -LiteralPath $manifestPath -Raw |
            ConvertFrom-Json
    }
    catch {
        throw "Dependency lock manifest is not valid JSON: $($_.Exception.Message)"
    }

    $manifestProperties = @($manifest.PSObject.Properties.Name)
    if ($manifestProperties -cnotcontains 'schemaVersion' -or
        $manifestProperties -cnotcontains 'dependencies' -or
        [int]$manifest.schemaVersion -ne 1) {
        throw 'Dependency lock manifest must use schemaVersion 1.'
    }

    $dependencies = @($manifest.dependencies)
    if ($dependencies.Count -ne 2) {
        throw 'Dependency lock manifest must contain exactly two dependencies.'
    }
    $requiredProperties = @(
        'id',
        'version',
        'uri',
        'archiveFileName',
        'sha256',
        'installDirectory',
        'requiredFiles'
    )
    $expectedIds = @('foobar2000-sdk', 'wtl')
    $seenIds = @{}
    foreach ($dependency in $dependencies) {
        $properties = @($dependency.PSObject.Properties.Name)
        foreach ($property in $requiredProperties) {
            if ($properties -cnotcontains $property) {
                throw "Dependency lock entry is missing '$property'."
            }
        }

        $id = [string]$dependency.id
        if ($expectedIds -cnotcontains $id -or $seenIds.ContainsKey($id)) {
            throw "Unexpected or duplicate dependency id: $id"
        }
        $seenIds[$id] = $true
        if ([string]::IsNullOrWhiteSpace([string]$dependency.version)) {
            throw "Dependency '$id' has no version."
        }

        try {
            $uri = [uri][string]$dependency.uri
        }
        catch {
            throw "Dependency '$id' has an invalid URI."
        }
        if (-not $uri.IsAbsoluteUri -or $uri.Scheme -cne 'https') {
            throw "Dependency '$id' must use an absolute HTTPS URI."
        }

        Assert-SafeLeafName -Value ([string]$dependency.archiveFileName) `
            -Field "$id archiveFileName"
        Assert-SafeLeafName -Value ([string]$dependency.installDirectory) `
            -Field "$id installDirectory"
        if ([string]$dependency.sha256 -cnotmatch '^[0-9A-F]{64}$') {
            throw "Dependency '$id' must have an uppercase SHA-256."
        }

        $requiredFiles = @($dependency.requiredFiles)
        if ($requiredFiles.Count -eq 0) {
            throw "Dependency '$id' must declare required files."
        }
        foreach ($requiredFile in $requiredFiles) {
            Assert-SafeRelativeFile -Value ([string]$requiredFile) `
                -DependencyId $id
        }
    }
    foreach ($expectedId in $expectedIds) {
        if (-not $seenIds.ContainsKey($expectedId)) {
            throw "Dependency lock is missing '$expectedId'."
        }
    }

    return [pscustomobject]@{
        Sha256 = $manifestSha256
        Dependencies = $dependencies
    }
}

function Get-RepositoryCacheKey {
    $normalized = $repository.TrimEnd(
        [System.IO.Path]::DirectorySeparatorChar,
        [System.IO.Path]::AltDirectorySeparatorChar
    ).ToUpperInvariant()
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        $bytes = [System.Text.Encoding]::UTF8.GetBytes($normalized)
        $digest = $sha.ComputeHash($bytes)
    }
    finally {
        $sha.Dispose()
    }
    $suffix = [System.BitConverter]::ToString($digest).
        Replace('-', '').
        Substring(0, 16).
        ToLowerInvariant()
    return $suffix
}

function Assert-RealDirectory {
    param(
        [Parameter(Mandatory)]
        [string] $Path,
        [Parameter(Mandatory)]
        [string] $Purpose
    )

    if (Test-Path -LiteralPath $Path) {
        $item = Get-Item -LiteralPath $Path -Force
        if (-not $item.PSIsContainer -or
            ($item.Attributes -band
                [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
            throw "Refusing unsafe existing $Purpose path: $Path"
        }
        return
    }
    [void](New-Item -ItemType Directory -Path $Path)
}

function Enter-BootstrapLock {
    param(
        [Parameter(Mandatory)]
        [string] $Path
    )

    $deadline = [DateTime]::UtcNow.AddSeconds(60)
    while ($true) {
        try {
            return [System.IO.File]::Open(
                $Path,
                [System.IO.FileMode]::OpenOrCreate,
                [System.IO.FileAccess]::ReadWrite,
                [System.IO.FileShare]::None
            )
        }
        catch [System.IO.IOException] {
            if ([DateTime]::UtcNow -ge $deadline) {
                throw "Timed out waiting for dependency bootstrap lock: $Path"
            }
            Start-Sleep -Milliseconds 100
        }
    }
}

function Get-DependencyProblem {
    param(
        [Parameter(Mandatory)]
        [string] $Root,
        [Parameter(Mandatory)]
        [object] $Dependency,
        [Parameter(Mandatory)]
        [string] $ManifestSha256
    )

    if (-not (Test-Path -LiteralPath $Root -PathType Container)) {
        return 'directory is missing'
    }
    $item = Get-Item -LiteralPath $Root -Force
    if (($item.Attributes -band
            [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
        return 'installation target is a reparse point'
    }
    foreach ($relative in @($Dependency.requiredFiles)) {
        if (-not (Test-Path -LiteralPath (Join-Path $Root $relative) `
                -PathType Leaf)) {
            return "required file is missing: $relative"
        }
    }

    $stampPath = Join-Path $Root $stampFileName
    if (-not (Test-Path -LiteralPath $stampPath -PathType Leaf)) {
        return "identity stamp is missing: $stampFileName"
    }
    try {
        $stamp = Get-Content -LiteralPath $stampPath -Raw |
            ConvertFrom-Json
    }
    catch {
        return "identity stamp is invalid JSON: $($_.Exception.Message)"
    }
    try {
        if ([int]$stamp.schemaVersion -ne 1 -or
            [string]$stamp.manifestSha256 -cne $ManifestSha256 -or
            [string]$stamp.dependencyId -cne [string]$Dependency.id -or
            [string]$stamp.version -cne [string]$Dependency.version -or
            [string]$stamp.archiveSha256 -cne [string]$Dependency.sha256 -or
            [string]$stamp.installDirectory -cne
                [string]$Dependency.installDirectory) {
            return 'identity stamp does not match the dependency lock'
        }
    }
    catch {
        return "identity stamp is incomplete: $($_.Exception.Message)"
    }
    return $null
}

function Write-DependencyStamp {
    param(
        [Parameter(Mandatory)]
        [string] $Root,
        [Parameter(Mandatory)]
        [object] $Dependency,
        [Parameter(Mandatory)]
        [string] $ManifestSha256
    )

    $stamp = [ordered]@{
        schemaVersion = 1
        manifestSha256 = $ManifestSha256
        dependencyId = [string]$Dependency.id
        version = [string]$Dependency.version
        archiveSha256 = [string]$Dependency.sha256
        installDirectory = [string]$Dependency.installDirectory
    }
    $json = ($stamp | ConvertTo-Json) + [Environment]::NewLine
    [System.IO.File]::WriteAllText(
        (Join-Path $Root $stampFileName),
        $json,
        [System.Text.UTF8Encoding]::new($false)
    )
}

function Get-PinnedArchive {
    param(
        [Parameter(Mandatory)]
        [object] $Dependency,
        [Parameter(Mandatory)]
        [string] $Downloads
    )

    $expected = [string]$Dependency.sha256
    $archiveName = '{0}-{1}' -f
        $expected.ToLowerInvariant(),
        [string]$Dependency.archiveFileName
    $archive = Join-Path $Downloads $archiveName
    $archiveExists = Test-Path -LiteralPath $archive
    if ($archiveExists -and
        -not (Test-Path -LiteralPath $archive -PathType Leaf)) {
        throw "Refusing unsafe archive cache path: $archive"
    }
    if ($archiveExists -and -not $RefreshArchives) {
        $actual = (
            Get-FileHash -LiteralPath $archive -Algorithm SHA256
        ).Hash.ToUpperInvariant()
        if ($actual -cne $expected) {
            throw "Cached dependency hash mismatch for $archiveName. " +
                "Expected $expected; got $actual. Refusing to overwrite it."
        }
        return $archive
    }

    $partial = "$archive.partial-$PID-$([guid]::NewGuid().ToString('N'))"
    try {
        Invoke-WebRequest -Uri ([uri][string]$Dependency.uri) `
            -OutFile $partial -UseBasicParsing
        if (-not (Test-Path -LiteralPath $partial -PathType Leaf)) {
            throw "Dependency download did not create a file: $partial"
        }
        $partialHash = (
            Get-FileHash -LiteralPath $partial -Algorithm SHA256
        ).Hash.ToUpperInvariant()
        if ($partialHash -cne $expected) {
            throw "Dependency hash mismatch for $archiveName. " +
                "Expected $expected; got $partialHash. The cache was unchanged."
        }

        if (Test-Path -LiteralPath $archive) {
            if (-not (Test-Path -LiteralPath $archive -PathType Leaf)) {
                throw "Refusing unsafe archive cache path: $archive"
            }
            $currentHash = (
                Get-FileHash -LiteralPath $archive -Algorithm SHA256
            ).Hash.ToUpperInvariant()
            if ($currentHash -ceq $expected -and -not $RefreshArchives) {
                return $archive
            }
            if ($currentHash -cne $expected -and -not $RefreshArchives) {
                throw "Concurrent archive cache mismatch for $archiveName. " +
                    'Refusing to overwrite it.'
            }
        }

        Move-Item -LiteralPath $partial -Destination $archive -Force
        $partial = $null
        $finalHash = (
            Get-FileHash -LiteralPath $archive -Algorithm SHA256
        ).Hash.ToUpperInvariant()
        if ($finalHash -cne $expected) {
            throw "Atomic archive move produced an invalid cache file: $archive"
        }
        return $archive
    }
    finally {
        if ($partial -and (Test-Path -LiteralPath $partial)) {
            Remove-Item -LiteralPath $partial -Force
        }
    }
}

function Install-PinnedDependency {
    param(
        [Parameter(Mandatory)]
        [object] $Dependency,
        [Parameter(Mandatory)]
        [string] $InstallRoot,
        [Parameter(Mandatory)]
        [string] $Downloads,
        [Parameter(Mandatory)]
        [string] $SevenZip,
        [Parameter(Mandatory)]
        [string] $ManifestSha256
    )

    $target = Join-Path $InstallRoot ([string]$Dependency.installDirectory)
    if (Test-Path -LiteralPath $target) {
        $problem = Get-DependencyProblem -Root $target `
            -Dependency $Dependency -ManifestSha256 $ManifestSha256
        if ($problem) {
            throw "Refusing existing dependency path '$target': $problem. " +
                'Review and remove or migrate it explicitly.'
        }
        if ($RefreshArchives) {
            [void](Get-PinnedArchive -Dependency $Dependency `
                    -Downloads $Downloads)
        }
        Write-Host "$($Dependency.id) $($Dependency.version) is ready."
        return $target
    }

    $archive = Get-PinnedArchive -Dependency $Dependency `
        -Downloads $Downloads
    $stageToken = [guid]::NewGuid().ToString('N').Substring(0, 16)
    $stage = Join-Path $InstallRoot ".s-$PID-$stageToken"
    $longestRequiredPath = @(
        $stage
        @($Dependency.requiredFiles | ForEach-Object {
                Join-Path $stage ([string]$_)
            })
    ) | Sort-Object Length -Descending | Select-Object -First 1
    if ($longestRequiredPath.Length -ge 240) {
        throw "Dependency extraction path is too long: " +
            "$longestRequiredPath. Choose a shorter repository or -CacheRoot."
    }
    [void](New-Item -ItemType Directory -Path $stage)
    try {
        $extractArgs = @(
            'x', '-y', '-bd', '-bso1', '-bse1', '-bsp0',
            "-o$stage", '--', $archive
        )
        $extractOutput = @(& $SevenZip @extractArgs)
        $extractExitCode = $LASTEXITCODE
        foreach ($line in $extractOutput) {
            Write-Host $line
        }
        if ($extractExitCode -ne 0) {
            throw "7-Zip failed with exit code $extractExitCode for $archive."
        }
        $reparsePoint = Get-ChildItem -LiteralPath $stage -Recurse -Force |
            Where-Object {
                ($_.Attributes -band
                    [System.IO.FileAttributes]::ReparsePoint) -ne 0
            } |
            Select-Object -First 1
        if ($reparsePoint) {
            throw "Archive for $($Dependency.id) extracted a forbidden " +
                "reparse point: $($reparsePoint.FullName)"
        }
        foreach ($relative in @($Dependency.requiredFiles)) {
            if (-not (Test-Path -LiteralPath (Join-Path $stage $relative) `
                    -PathType Leaf)) {
                throw "Archive for $($Dependency.id) is missing: $relative"
            }
        }
        Write-DependencyStamp -Root $stage -Dependency $Dependency `
            -ManifestSha256 $ManifestSha256
        $stageProblem = Get-DependencyProblem -Root $stage `
            -Dependency $Dependency -ManifestSha256 $ManifestSha256
        if ($stageProblem) {
            throw "Staged dependency failed validation: $stageProblem"
        }

        if (Test-Path -LiteralPath $target) {
            $existingProblem = Get-DependencyProblem -Root $target `
                -Dependency $Dependency -ManifestSha256 $ManifestSha256
            if ($existingProblem) {
                throw "Concurrent dependency path '$target' is unsafe: " +
                    $existingProblem
            }
            return $target
        }
        Move-Item -LiteralPath $stage -Destination $target
        $stage = $null
        Write-Host "Installed $($Dependency.id) $($Dependency.version)."
        return $target
    }
    finally {
        if ($stage -and (Test-Path -LiteralPath $stage)) {
            Remove-Item -LiteralPath $stage -Recurse -Force
        }
    }
}

function Get-JunctionTarget {
    param(
        [Parameter(Mandatory)]
        [System.IO.FileSystemInfo] $Item
    )

    $targetProperty = $Item.PSObject.Properties['Target']
    if (-not $targetProperty) {
        return $null
    }
    $targets = @($targetProperty.Value)
    if ($targets.Count -ne 1 -or
        [string]::IsNullOrWhiteSpace([string]$targets[0])) {
        return $null
    }
    $target = [string]$targets[0]
    if (-not [System.IO.Path]::IsPathRooted($target)) {
        $target = Join-Path $Item.Parent.FullName $target
    }
    return Get-FullPath -Path $target
}

function Assert-JunctionReady {
    param(
        [Parameter(Mandatory)]
        [string] $Path,
        [Parameter(Mandatory)]
        [string] $Target
    )

    if (-not (Test-Path -LiteralPath $Path)) {
        return
    }
    $item = Get-Item -LiteralPath $Path -Force
    $linkTypeProperty = $item.PSObject.Properties['LinkType']
    if (-not $item.PSIsContainer -or
        ($item.Attributes -band
            [System.IO.FileAttributes]::ReparsePoint) -eq 0 -or
        -not $linkTypeProperty -or
        [string]$linkTypeProperty.Value -cne 'Junction') {
        throw "Refusing existing non-junction dependency path: $Path"
    }
    $actualTarget = Get-JunctionTarget -Item $item
    $expectedTarget = Get-FullPath -Path $Target
    if (-not $actualTarget -or
        -not $actualTarget.Equals(
            $expectedTarget,
            [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing mismatched dependency junction: $Path"
    }
}

function Ensure-DependencyJunction {
    param(
        [Parameter(Mandatory)]
        [string] $Path,
        [Parameter(Mandatory)]
        [string] $Target
    )

    Assert-JunctionReady -Path $Path -Target $Target
    if (-not (Test-Path -LiteralPath $Path)) {
        [void](New-Item -ItemType Junction -Path $Path -Target $Target)
    }
    Assert-JunctionReady -Path $Path -Target $Target
}

$manifestData = Get-ManifestData
$cacheSetting = $null
if ($PSBoundParameters.ContainsKey('CacheRoot')) {
    $cacheSetting = $CacheRoot
}
else {
    $cacheSetting = [Environment]::GetEnvironmentVariable(
        'FOOBAR2000_DEV_TOOLS_ROOT',
        [EnvironmentVariableTarget]::Process
    )
}
$centralMode = -not [string]::IsNullOrWhiteSpace($cacheSetting)

Assert-RealDirectory -Path $vendor -Purpose 'vendor directory'
if ($centralMode) {
    $centralRoot = Get-FullPath -Path $cacheSetting
    $centralPathRoot = [System.IO.Path]::GetPathRoot($centralRoot)
    if ($centralRoot.StartsWith(
            '\\',
            [System.StringComparison]::Ordinal) -or
        $centralRoot.Equals(
            $centralPathRoot,
            [System.StringComparison]::OrdinalIgnoreCase)) {
        throw 'The central dependency cache must be a non-root local path.'
    }
    if (Test-SameOrChildPath -Candidate $centralRoot -Parent $repository) {
        throw 'The central dependency cache must be outside the repository.'
    }
    Assert-RealDirectory -Path $centralRoot -Purpose 'central cache root'
    $repositoriesRoot = Join-Path $centralRoot 'r'
    $downloads = Join-Path $centralRoot 'downloads'
    Assert-RealDirectory -Path $repositoriesRoot `
        -Purpose 'central repository-cache directory'
    Assert-RealDirectory -Path $downloads `
        -Purpose 'shared dependency-download directory'

    $repositoryCache = Join-Path $repositoriesRoot (Get-RepositoryCacheKey)
    Assert-RealDirectory -Path $repositoryCache `
        -Purpose 'per-repository cache directory'
    $manifestKey = $manifestData.Sha256.Substring(0, 16).ToLowerInvariant()
    $manifestCache = Join-Path $repositoryCache $manifestKey
    Assert-RealDirectory -Path $manifestCache `
        -Purpose 'lock-specific cache directory'
    $installRoot = Join-Path $manifestCache 'd'
    Assert-RealDirectory -Path $installRoot `
        -Purpose 'dependency installation cache'
    $lockPath = Join-Path $repositoryCache '.bootstrap.lock'

    foreach ($dependency in $manifestData.Dependencies) {
        $junction = Join-Path $vendor (
            [string]$dependency.installDirectory
        )
        $target = Join-Path $installRoot (
            [string]$dependency.installDirectory
        )
        Assert-JunctionReady -Path $junction -Target $target
    }
}
else {
    $downloads = Join-Path $vendor '.downloads'
    Assert-RealDirectory -Path $downloads `
        -Purpose 'repository dependency-download directory'
    $installRoot = $vendor
    $lockPath = Join-Path $downloads '.bootstrap.lock'
}

$sevenZip = Resolve-SevenZip
$bootstrapLock = Enter-BootstrapLock -Path $lockPath
try {
    foreach ($dependency in $manifestData.Dependencies) {
        $target = Install-PinnedDependency -Dependency $dependency `
            -InstallRoot $installRoot -Downloads $downloads `
            -SevenZip $sevenZip `
            -ManifestSha256 $manifestData.Sha256
        if ($centralMode) {
            $junction = Join-Path $vendor (
                [string]$dependency.installDirectory
            )
            Ensure-DependencyJunction -Path $junction -Target $target
        }
    }
}
finally {
    $bootstrapLock.Dispose()
}

if ($centralMode) {
    Write-Host "Central dependency cache: $repositoryCache"
    Write-Host "Shared archive cache: $downloads"
}
else {
    Write-Host "Repository-local dependency cache: $vendor"
}
Write-Host "Dependency lock SHA-256: $($manifestData.Sha256)"
Write-Host 'Pinned build dependencies are ready.'
