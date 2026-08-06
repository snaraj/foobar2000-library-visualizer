# Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
# SPDX-License-Identifier: MIT

[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string] $FoobarProfilePath,

    [ValidateSet('Debug', 'Release')]
    [string] $Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Assert-ContainedPath {
    param([string] $Root, [string] $Candidate, [string] $Purpose)
    $prefix = $Root.TrimEnd(
        [IO.Path]::DirectorySeparatorChar,
        [IO.Path]::AltDirectorySeparatorChar
    ) + [IO.Path]::DirectorySeparatorChar
    if (-not $Candidate.StartsWith(
            $prefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw "$Purpose escapes its expected root: $Candidate"
    }
}

function Assert-RealDirectoryChain {
    param([string] $Path, [string] $Purpose)
    $current = Get-Item -LiteralPath $Path -Force
    if (-not $current.PSIsContainer) {
        throw "$Purpose is not a directory: $Path"
    }
    while ($null -ne $current) {
        if (($current.Attributes -band
                [IO.FileAttributes]::ReparsePoint) -ne 0) {
            throw "$Purpose contains a reparse point: $($current.FullName)"
        }
        $current = $current.Parent
    }
}

$workspace = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$component = 'foo_library_visualizer'
$profile = [System.IO.Path]::GetFullPath($FoobarProfilePath)
$builtDll = Join-Path $workspace (
    "build\x64\$Configuration\$component\$component.dll"
)

if (Get-Process -Name 'foobar2000' -ErrorAction SilentlyContinue) {
    throw 'Close foobar2000 before installing a native test component.'
}
if (-not (Test-Path -LiteralPath $profile -PathType Container)) {
    throw "foobar2000 profile directory does not exist: $profile"
}
if (-not (Test-Path -LiteralPath $builtDll -PathType Leaf)) {
    throw "Built x64 component DLL does not exist: $builtDll"
}
$profile = [IO.Path]::GetFullPath(
    (Get-Item -LiteralPath $profile -Force).FullName
)
Assert-RealDirectoryChain -Path $profile -Purpose 'foobar2000 profile boundary'

$sourceHash = (
    Get-FileHash -LiteralPath $builtDll -Algorithm SHA256
).Hash
$userComponentsRoot = [IO.Path]::GetFullPath(
    (Join-Path $profile 'user-components-x64')
)
Assert-ContainedPath -Root $profile -Candidate $userComponentsRoot -Purpose 'x64 component root'
New-Item -ItemType Directory -Path $userComponentsRoot -Force |
    Out-Null
Assert-RealDirectoryChain -Path $userComponentsRoot -Purpose 'x64 component root'

$componentRoot = [IO.Path]::GetFullPath(
    (Join-Path $userComponentsRoot $component)
)
Assert-ContainedPath -Root $userComponentsRoot -Candidate $componentRoot -Purpose 'component directory'
New-Item -ItemType Directory -Path $componentRoot -Force | Out-Null
Assert-RealDirectoryChain -Path $componentRoot -Purpose 'component directory'

$nestedX64 = Join-Path $componentRoot 'x64'
if (Test-Path -LiteralPath $nestedX64) {
    throw (
        'Refusing to install beside a nested active x64 directory. ' +
        "Remove the stale directory first: $nestedX64"
    )
}

$destination = [IO.Path]::GetFullPath(
    (Join-Path $componentRoot "$component.dll")
)
Assert-ContainedPath -Root $componentRoot -Candidate $destination -Purpose 'component DLL'
if ((Test-Path -LiteralPath $destination) -and
    -not (Test-Path -LiteralPath $destination -PathType Leaf)) {
    throw "Component DLL target is not a file: $destination"
}

$backupDestination = $null
if (Test-Path -LiteralPath $destination -PathType Leaf) {
    $existingHash = (
        Get-FileHash -LiteralPath $destination -Algorithm SHA256
    ).Hash
    if ($existingHash -eq $sourceHash) {
        Write-Host "Already installed $destination"
        Write-Host "SHA-256 $sourceHash"
        return
    }
    $updatesRoot = [IO.Path]::GetFullPath(
        (Join-Path $profile 'component-updates')
    )
    Assert-ContainedPath -Root $profile -Candidate $updatesRoot -Purpose 'component backup root'
    New-Item -ItemType Directory -Path $updatesRoot -Force | Out-Null
    Assert-RealDirectoryChain -Path $updatesRoot -Purpose 'component backup root'
    $stamp = [DateTime]::UtcNow.ToString(
        'yyyyMMdd-HHmmss-fff',
        [Globalization.CultureInfo]::InvariantCulture
    )
    $backupRoot = Join-Path $updatesRoot (
        "test-backup-$stamp-library-visualizer"
    )
    New-Item -ItemType Directory -Path $backupRoot | Out-Null
    Assert-RealDirectoryChain -Path $backupRoot -Purpose 'component backup directory'
    $backupDestination = Join-Path $backupRoot "$component.dll"
    Copy-Item -LiteralPath $destination -Destination $backupDestination
    if ((Get-FileHash -LiteralPath $backupDestination -Algorithm SHA256).Hash -ne $existingHash) {
        throw 'Backup DLL hash does not match the installed component.'
    }
}

Assert-RealDirectoryChain -Path $componentRoot -Purpose 'component directory'
Copy-Item -LiteralPath $builtDll -Destination $destination -Force
$destinationHash = (
    Get-FileHash -LiteralPath $destination -Algorithm SHA256
).Hash
if ($sourceHash -ne $destinationHash) {
    throw 'Installed DLL hash does not match the current x64 build output.'
}

if ($backupDestination) {
    Write-Host "Backed up $backupDestination"
}
Write-Host "Installed $destination"
Write-Host "SHA-256 $destinationHash"
