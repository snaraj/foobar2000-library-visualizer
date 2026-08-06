# Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
# SPDX-License-Identifier: MIT

[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string] $Configuration = 'Release',

    # Optional supplemental corpus. Files are routed by bytes, not suffix, so
    # renamed GIF/WebP/MP4 inputs exercise the same policy as production.
    [string] $FixtureDirectory = ''
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$workspace = [System.IO.Path]::GetFullPath(
    (Join-Path $PSScriptRoot '..')
)
$fixtureRoot = Join-Path $workspace 'tests\fixtures'
$project = Join-Path $workspace 'tests\media_fixture_probe.vcxproj'
$probe = Join-Path $workspace `
    "build\x64\$Configuration\tests\media_fixture_probe.exe"

function Find-MSBuild {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} `
        'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $candidate = & $vswhere -latest -products * `
            -requires Microsoft.Component.MSBuild `
            -find 'MSBuild\**\Bin\MSBuild.exe' |
            Select-Object -First 1
        if ($candidate) {
            return $candidate
        }
    }

    $known = @(
        (Join-Path ${env:ProgramFiles} `
            'Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe'),
        (Join-Path ${env:ProgramFiles(x86)} `
            'Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe')
    )
    foreach ($candidate in $known) {
        if (Test-Path -LiteralPath $candidate) {
            return $candidate
        }
    }
    throw 'MSBuild was not found. Install Visual Studio 2022 Build Tools.'
}

function Invoke-MediaProbe {
    param(
        [Parameter(Mandatory = $true)]
        [string[]] $Arguments,

        [Parameter(Mandatory = $true)]
        [string] $Description
    )

    Write-Host "Running: $Description"
    & $probe @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$Description failed with exit code $LASTEXITCODE."
    }
}

function Test-SystemWicDecoder([string] $Path) {
    $stream = $null
    try {
        Add-Type -AssemblyName PresentationCore
        $stream = [System.IO.File]::OpenRead($Path)
        $decoder = [Windows.Media.Imaging.BitmapDecoder]::Create(
            $stream,
            [Windows.Media.Imaging.BitmapCreateOptions]::
                PreservePixelFormat,
            [Windows.Media.Imaging.BitmapCacheOption]::OnLoad
        )
        return $decoder.Frames.Count -gt 0
    }
    catch {
        return $false
    }
    finally {
        if ($stream) {
            $stream.Dispose()
        }
    }
}

function Get-MediaSignatureKind {
    param(
        [Parameter(Mandatory = $true)]
        [string] $Path
    )

    [byte[]] $bytes = New-Object byte[] 32
    $stream = $null
    try {
        $stream = [System.IO.File]::Open(
            $Path,
            [System.IO.FileMode]::Open,
            [System.IO.FileAccess]::Read,
            [System.IO.FileShare]::ReadWrite -bor
                [System.IO.FileShare]::Delete)
        $count = $stream.Read($bytes, 0, $bytes.Length)
    }
    finally {
        if ($stream) {
            $stream.Dispose()
        }
    }

    if ($count -ge 6) {
        $gif = [System.Text.Encoding]::ASCII.GetString($bytes, 0, 6)
        if ($gif -eq 'GIF87a' -or $gif -eq 'GIF89a') {
            return 'Gif'
        }
    }
    if ($count -ge 8 -and
        $bytes[0] -eq 0x89 -and
        $bytes[1] -eq [byte][char]'P' -and
        $bytes[2] -eq [byte][char]'N' -and
        $bytes[3] -eq [byte][char]'G' -and
        $bytes[4] -eq 0x0D -and
        $bytes[5] -eq 0x0A -and
        $bytes[6] -eq 0x1A -and
        $bytes[7] -eq 0x0A) {
        return 'Png'
    }
    if ($count -ge 3 -and
        $bytes[0] -eq 0xFF -and
        $bytes[1] -eq 0xD8 -and
        $bytes[2] -eq 0xFF) {
        return 'Still'
    }
    if ($count -ge 2 -and
        $bytes[0] -eq [byte][char]'B' -and
        $bytes[1] -eq [byte][char]'M') {
        return 'Still'
    }
    if ($count -ge 12) {
        $riff = [System.Text.Encoding]::ASCII.GetString($bytes, 0, 4)
        $riffKind = [System.Text.Encoding]::ASCII.GetString($bytes, 8, 4)
        if ($riff -eq 'RIFF' -and $riffKind -eq 'WEBP') {
            return 'WebP'
        }
        if ($riff -eq 'RIFF' -and $riffKind -eq 'AVI ') {
            return 'Video'
        }
    }

    [byte[]] $asf = @(
        0x30, 0x26, 0xB2, 0x75, 0x8E, 0x66, 0xCF, 0x11,
        0xA6, 0xD9, 0x00, 0xAA, 0x00, 0x62, 0xCE, 0x6C
    )
    if ($count -ge $asf.Length) {
        $matchesAsf = $true
        for ($index = 0; $index -lt $asf.Length; ++$index) {
            if ($bytes[$index] -ne $asf[$index]) {
                $matchesAsf = $false
                break
            }
        }
        if ($matchesAsf) {
            return 'Video'
        }
    }

    if ($count -ge 8) {
        [uint32] $atomSize =
            ([uint32] $bytes[0] -shl 24) -bor
            ([uint32] $bytes[1] -shl 16) -bor
            ([uint32] $bytes[2] -shl 8) -bor
            [uint32] $bytes[3]
        $atomName =
            [System.Text.Encoding]::ASCII.GetString($bytes, 4, 4)
        $knownAtom = $atomName -in @(
            'ftyp', 'moov', 'mdat', 'wide', 'free', 'skip'
        )
        if (($atomSize -eq 1 -or $atomSize -ge 8) -and $knownAtom) {
            return 'Video'
        }
    }

    return 'Unsupported'
}

$gifPath = Join-Path $fixtureRoot 'animated.gif'
$stillPath = Join-Path $fixtureRoot 'still.bmp'
$pngPath = Join-Path $fixtureRoot 'still.png'
$videoPath = Join-Path $fixtureRoot 'loop.mp4'
$fixturePaths = @{
    'animated.gif' = $gifPath
    'loop.mp4' = $videoPath
    'still.bmp' = $stillPath
    'still.png' = $pngPath
}
$fixtureManifest = Join-Path $fixtureRoot 'SHA256SUMS.txt'
if (-not (Test-Path -LiteralPath $fixtureManifest -PathType Leaf)) {
    throw "Bundled media checksum manifest is missing: $fixtureManifest"
}
$expectedFixtureHashes = @{}
foreach ($line in Get-Content -LiteralPath $fixtureManifest) {
    if ($line -notmatch '^([0-9A-Fa-f]{64}) [*]([A-Za-z0-9_.-]+)$') {
        throw "Malformed bundled media checksum line: $line"
    }
    $name = $Matches[2]
    if (-not $fixturePaths.ContainsKey($name) -or
        $expectedFixtureHashes.ContainsKey($name)) {
        throw "Unexpected or duplicate bundled media checksum: $name"
    }
    $expectedFixtureHashes[$name] = $Matches[1].ToUpperInvariant()
}
if ($expectedFixtureHashes.Count -ne $fixturePaths.Count) {
    throw 'Bundled media checksum manifest is incomplete.'
}
foreach ($name in $fixturePaths.Keys) {
    $required = $fixturePaths[$name]
    if (-not (Test-Path -LiteralPath $required -PathType Leaf)) {
        throw "Required bundled media fixture is missing: $required"
    }
    $actual = (Get-FileHash -Algorithm SHA256 `
        -LiteralPath $required).Hash
    if ($actual -ne $expectedFixtureHashes[$name]) {
        throw "Bundled media fixture hash mismatch: $name"
    }
}
$msbuild = Find-MSBuild
Write-Host 'Building: production media fixture probe'
& $msbuild $project /m /t:Build `
    /p:Configuration=$Configuration /p:Platform=x64 `
    /p:PlatformToolset=v143 /v:minimal
if ($LASTEXITCODE -ne 0) {
    throw "Media fixture probe build failed with exit code $LASTEXITCODE."
}
if (-not (Test-Path -LiteralPath $probe -PathType Leaf)) {
    throw "Media fixture probe was not produced: $probe"
}

$tempRoot = Join-Path ([System.IO.Path]::GetTempPath()) `
    ('library-visualizer-media-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $tempRoot | Out-Null
$reparseLink = $null
try {
    $disguisedGifPath = Join-Path $tempRoot 'animated-gif-disguised.png'
    Copy-Item -LiteralPath $gifPath -Destination $disguisedGifPath

    # Deterministic three-frame 8x8 APNG. Embedded bytes make the default
    # gate self-contained and exercise APNG timing/compositing without Python.
    $apngPath = Join-Path $tempRoot 'animated-apng.png'
    $apngBase64 = @'
iVBORw0KGgoAAAANSUhEUgAAAAgAAAAICAYAAADED76LAAAACGFjVEwAAAADAAAAAM7tusAAAAAaZmNUTAAAAAAAAAAIAAAACAAAAAAAAAAAAAEACgAA8k66YgAAABJJREFUeJxj+M/A8B8fZhgZCgDC13+BL3HgAQAAABpmY1RMAAAAAQAAAAgAAAAIAAAAAAAAAAAAAQAKAABpPVC2AAAAE2ZkQVQAAAACeJxjYPhPAI4MBQCDF3+BNQcoYAAAABpmY1RMAAAAAwAAAAgAAAAIAAAAAAAAAAAAAQAKAACEq4NfAAAAFWZkQVQAAAAEeJxjYGD4/x8/HhEKAENXf4F4/VgQAAAAAElFTkSuQmCC
'@
    [System.IO.File]::WriteAllBytes(
        $apngPath,
        [System.Convert]::FromBase64String($apngBase64.Trim()))

    # Valid one-pixel WebP with a deliberately misleading PNG suffix. WIC
    # must be selected from RIFF/WEBP bytes rather than the extension.
    $webpPath = Join-Path $tempRoot 'webp-disguised.png'
    $webpBase64 =
        'UklGRiIAAABXRUJQVlA4IBYAAAAwAQCdASoBAAEADsD+JaQAA3AAAAAA'
    [System.IO.File]::WriteAllBytes(
        $webpPath,
        [System.Convert]::FromBase64String($webpBase64))

    # Exercise the production path authority boundary without resolving any
    # network name. The local junction proves that every reparse component is
    # rejected before the media worker receives a path.
    $reparseTarget = Join-Path $tempRoot 'reparse-target'
    New-Item -ItemType Directory -Path $reparseTarget | Out-Null
    $reparseTargetMedia = Join-Path $reparseTarget 'still.bmp'
    Copy-Item -LiteralPath $stillPath -Destination $reparseTargetMedia
    $reparseLink = Join-Path $tempRoot 'reparse-link'
    New-Item -ItemType Junction `
        -Path $reparseLink -Target $reparseTarget | Out-Null
    $reparseMedia = Join-Path $reparseLink 'still.bmp'

    Invoke-MediaProbe `
        -Arguments @(
            '--path-security', $tempRoot, $stillPath, $reparseMedia) `
        -Description 'production local-media path authority boundary'
    Invoke-MediaProbe `
        -Arguments @('--still-only', $stillPath) `
        -Description 'production still-image decoder'
    Invoke-MediaProbe `
        -Arguments @('--images-only', $gifPath, $apngPath) `
        -Description 'production animated GIF and APNG decoders'
    Invoke-MediaProbe `
        -Arguments @('--images-only', $gifPath, $pngPath) `
        -Description 'production RGBA PNG decoder'

    if (Test-SystemWicDecoder -Path $webpPath) {
        Invoke-MediaProbe `
            -Arguments @('--images-only', $disguisedGifPath, $webpPath) `
            -Description 'byte-routed disguised GIF and WebP decoders'
    }
    else {
        Write-Warning (
            'The Windows WIC WebP codec is unavailable. WebP runtime ' +
            'decode is skipped; byte-signature routing remains covered.'
        )
        Invoke-MediaProbe `
            -Arguments @('--images-only', $disguisedGifPath, $apngPath) `
            -Description 'byte-routed disguised GIF decoder'
    }
    Invoke-MediaProbe `
        -Arguments @($videoPath, $gifPath, $apngPath) `
        -Description 'production asynchronous MP4 loop decoder'

    if ($FixtureDirectory) {
        $externalRoot =
            [System.IO.Path]::GetFullPath($FixtureDirectory)
        if (-not (Test-Path -LiteralPath $externalRoot -PathType Container)) {
            throw "FixtureDirectory does not exist: $externalRoot"
        }

        $groups = @{
            Gif = New-Object System.Collections.Generic.List[string]
            Png = New-Object System.Collections.Generic.List[string]
            WebP = New-Object System.Collections.Generic.List[string]
            Still = New-Object System.Collections.Generic.List[string]
            Video = New-Object System.Collections.Generic.List[string]
        }
        foreach ($file in Get-ChildItem -LiteralPath $externalRoot `
                -File -Recurse | Sort-Object FullName) {
            $kind = Get-MediaSignatureKind -Path $file.FullName
            if ($groups.ContainsKey($kind)) {
                $groups[$kind].Add($file.FullName)
                Write-Host "Signature route [$kind]: $($file.FullName)"
            }
        }
        $signatureTotals =
            ('External signature totals: GIF={0}, PNG/APNG={1}, ' +
             'WebP={2}, still={3}, video={4}') -f
                $groups.Gif.Count,
                $groups.Png.Count,
                $groups.WebP.Count,
                $groups.Still.Count,
                $groups.Video.Count
        Write-Host $signatureTotals

        # Bound supplemental corpus time. Raster probes are cheap; video loop
        # proof intentionally runs for 10.2 seconds, so test at most two.
        foreach ($path in $groups.Still | Select-Object -First 10) {
            Invoke-MediaProbe `
                -Arguments @('--still-only', $path) `
                -Description "external still fixture: $path"
        }
        foreach ($path in $groups.Gif | Select-Object -First 10) {
            Invoke-MediaProbe `
                -Arguments @('--images-only', $path, $apngPath) `
                -Description "external GIF fixture: $path"
        }
        foreach ($path in $groups.Png | Select-Object -First 10) {
            Invoke-MediaProbe `
                -Arguments @('--images-only', $gifPath, $path) `
                -Description "external WIC fixture: $path"
        }
        foreach ($path in $groups.WebP | Select-Object -First 10) {
            if (Test-SystemWicDecoder -Path $path) {
                Invoke-MediaProbe `
                    -Arguments @('--images-only', $gifPath, $path) `
                    -Description "external WebP fixture: $path"
            }
            else {
                Write-Warning (
                    'Skipping external WebP because the Windows WIC ' +
                    "WebP codec is unavailable: $path"
                )
            }
        }
        foreach ($path in $groups.Video | Select-Object -First 2) {
            Invoke-MediaProbe `
                -Arguments @($path, $gifPath, $apngPath) `
                -Description "external video fixture: $path"
        }
    }
}
finally {
    if ($reparseLink -and
        (Test-Path -LiteralPath $reparseLink)) {
        Remove-Item -LiteralPath $reparseLink -Force
    }
    if (Test-Path -LiteralPath $tempRoot -PathType Container) {
        [System.IO.Directory]::Delete($tempRoot, $true)
    }
}

Write-Host 'Library Visualizer production media fixture probes passed.'
