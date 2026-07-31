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

$userComponentsRoot = Join-Path $profile 'user-components-x64'
$componentRoot = Join-Path $userComponentsRoot $component
$nestedX64 = Join-Path $componentRoot 'x64'
if (Test-Path -LiteralPath $nestedX64) {
    throw (
        'Refusing to install beside a nested active x64 directory. ' +
        "Remove the stale directory first: $nestedX64"
    )
}

New-Item -ItemType Directory -Path $componentRoot -Force | Out-Null
$destination = Join-Path $componentRoot "$component.dll"
Copy-Item -LiteralPath $builtDll -Destination $destination -Force

$sourceHash = (
    Get-FileHash -LiteralPath $builtDll -Algorithm SHA256
).Hash
$destinationHash = (
    Get-FileHash -LiteralPath $destination -Algorithm SHA256
).Hash
if ($sourceHash -ne $destinationHash) {
    throw 'Installed DLL hash does not match the current x64 build output.'
}

Write-Host "Installed $destination"
Write-Host "SHA-256 $destinationHash"
