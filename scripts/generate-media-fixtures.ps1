# Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
# SPDX-License-Identifier: MIT

[CmdletBinding()]
param(
    [string] $FFmpegPath = 'ffmpeg',

    [string] $OutputDirectory = (
        Join-Path $PSScriptRoot '..\tests\fixtures'
    )
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

# This is the public, immutable LGPL build recorded in tests/fixtures/README.md.
# The generated hashes are also authoritative, but refusing a different encoder
# version makes a changed codec or muxer an explicit fixture review.
$expectedVersion =
    'ffmpeg version n7.1.5-12-g1fdbca85aa-20260802 '
$expectedFixtures = @{
    'animated.gif' = @{
        Length = 34894
        Hash = '9805AA5F3756D04186E2013EC4CE5030CCDAA28A137AC785C872222AFCBE0110'
    }
    'loop.mp4' = @{
        Length = 73696
        Hash = 'CBC078848340CDB9DAA470F6725075803AD2DE347AA856EDC4494DB159C11C27'
    }
    'still.bmp' = @{
        Length = 73782
        Hash = 'D66263638B586AC0E65C1344083F0AD3B534BE280D7F656D893A2C26D7B9CD4B'
    }
    'still.png' = @{
        Length = 677
        Hash = 'FA59D11B11C9FE572B9B9803FD096ACC140E036227513AAE37F2F47A302268D4'
    }
}

function Resolve-FFmpeg([string] $Candidate) {
    if (Test-Path -LiteralPath $Candidate -PathType Leaf) {
        return [System.IO.Path]::GetFullPath($Candidate)
    }
    $command = Get-Command $Candidate -CommandType Application `
        -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $command) {
        throw 'FFmpeg was not found. See tests/fixtures/README.md.'
    }
    return $command.Source
}

function Invoke-FFmpeg {
    param(
        [Parameter(Mandatory = $true)]
        [string] $Executable,

        [Parameter(Mandatory = $true)]
        [string[]] $Arguments
    )

    & $Executable -nostdin -hide_banner -loglevel error @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "FFmpeg fixture generation failed with exit code $LASTEXITCODE."
    }
}

function Write-Netpbm {
    param(
        [Parameter(Mandatory = $true)]
        [string] $Path,

        [Parameter(Mandatory = $true)]
        [string] $Header,

        [Parameter(Mandatory = $true)]
        [byte[]] $Pixels
    )

    $headerBytes = [System.Text.Encoding]::ASCII.GetBytes($Header)
    [byte[]] $bytes = New-Object byte[] (
        $headerBytes.Length + $Pixels.Length
    )
    [System.Buffer]::BlockCopy(
        $headerBytes, 0, $bytes, 0, $headerBytes.Length)
    [System.Buffer]::BlockCopy(
        $Pixels, 0, $bytes, $headerBytes.Length, $Pixels.Length)
    [System.IO.File]::WriteAllBytes($Path, $bytes)
}

function Write-StillPam([string] $Path) {
    $width = 192
    $height = 96
    [byte[]] $pixels = New-Object byte[] ($width * $height * 4)
    $offset = 0
    for ($y = 0; $y -lt $height; ++$y) {
        for ($x = 0; $x -lt $width; ++$x) {
            $checker = (([int]($x / 12) + [int]($y / 12)) % 2)
            $pixels[$offset++] = [byte](24 + (($x * 5) % 192))
            $pixels[$offset++] = [byte](36 + (($y * 7) % 176))
            $pixels[$offset++] = [byte](72 + ($checker * 144))
            $pixels[$offset++] = [byte](128 + (($x + $y) % 128))
        }
    }
    $header = "P7`nWIDTH $width`nHEIGHT $height`nDEPTH 4`n" +
        "MAXVAL 255`nTUPLTYPE RGB_ALPHA`nENDHDR`n"
    Write-Netpbm -Path $Path -Header $header -Pixels $pixels
}

function Write-GifPamFrames(
    [string] $Directory,
    [int] $FrameCount) {
    $width = 192
    $height = 96
    for ($frame = 0; $frame -lt $FrameCount; ++$frame) {
        [byte[]] $pixels = New-Object byte[] ($width * $height * 4)
        $offset = 0
        $centerX = (($frame * 9) % 232) - 20
        $centerY = 48 + [int](20 * [Math]::Sin($frame * [Math]::PI / 12))
        for ($y = 0; $y -lt $height; ++$y) {
            for ($x = 0; $x -lt $width; ++$x) {
                $dx = $x - $centerX
                $dy = $y - $centerY
                $insideDisc = ($dx * $dx + $dy * $dy) -le 324
                $insideAnchor =
                    [Math]::Abs($x - 96) -lt 12 -and
                    [Math]::Abs($y - 48) -lt 12
                $insideRibbon =
                    $y -ge 66 -and $y -lt 86 -and
                    (($x + ($frame * 7)) % 48) -lt 22
                if ($insideDisc -or $insideAnchor) {
                    $pixels[$offset++] = [byte](240 - (($frame * 5) % 96))
                    $pixels[$offset++] = [byte](72 + (($x * 3) % 144))
                    $pixels[$offset++] = [byte](48 + (($y * 5) % 160))
                    $pixels[$offset++] = 255
                }
                elseif ($insideRibbon) {
                    $pixels[$offset++] = 32
                    $pixels[$offset++] = [byte](128 + (($x + $frame) % 96))
                    $pixels[$offset++] = 240
                    $pixels[$offset++] = 255
                }
                else {
                    $pixels[$offset++] = 0
                    $pixels[$offset++] = 0
                    $pixels[$offset++] = 0
                    $pixels[$offset++] = 0
                }
            }
        }
        $header = "P7`nWIDTH $width`nHEIGHT $height`nDEPTH 4`n" +
            "MAXVAL 255`nTUPLTYPE RGB_ALPHA`nENDHDR`n"
        $name = 'gif-{0:D2}.pam' -f $frame
        Write-Netpbm -Path (Join-Path $Directory $name) `
            -Header $header -Pixels $pixels
    }
}

function Write-VideoPpmFrames(
    [string] $Directory,
    [int] $FrameCount) {
    $width = 160
    $height = 90
    for ($frame = 0; $frame -lt $FrameCount; ++$frame) {
        [byte[]] $pixels = New-Object byte[] ($width * $height * 3)
        $offset = 0
        $blockX = ($frame * 7) % $width
        for ($y = 0; $y -lt $height; ++$y) {
            for ($x = 0; $x -lt $width; ++$x) {
                $highlight =
                    [Math]::Abs($x - $blockX) -lt 12 -and
                    $y -ge 18 -and $y -lt 72
                if ($highlight) {
                    $pixels[$offset++] = 255
                    $pixels[$offset++] = [byte](48 + (($frame * 11) % 160))
                    $pixels[$offset++] = 24
                }
                else {
                    $pixels[$offset++] = [byte](($x * 3 + $frame * 19) % 256)
                    $pixels[$offset++] = [byte](($y * 5 + $frame * 23) % 256)
                    $pixels[$offset++] = [byte](($x + $y * 2 + $frame * 29) % 256)
                }
            }
        }
        $header = "P6`n$width $height`n255`n"
        $name = 'video-{0:D2}.ppm' -f $frame
        Write-Netpbm -Path (Join-Path $Directory $name) `
            -Header $header -Pixels $pixels
    }
}

$ffmpeg = Resolve-FFmpeg $FFmpegPath
$version = @(& $ffmpeg -version 2>&1)
if ($LASTEXITCODE -ne 0 -or $version.Count -eq 0) {
    throw 'FFmpeg version inspection failed.'
}
$versionLine = [string] $version[0]
if (-not $versionLine.StartsWith(
        $expectedVersion,
        [System.StringComparison]::Ordinal)) {
    throw "Unexpected FFmpeg build: $versionLine"
}

$tempRoot = Join-Path ([System.IO.Path]::GetTempPath()) `
    ('library-visualizer-fixtures-' + [guid]::NewGuid().ToString('N'))
$sourceRoot = Join-Path $tempRoot 'source'
$generatedRoot = Join-Path $tempRoot 'generated'
New-Item -ItemType Directory -Path $sourceRoot,$generatedRoot | Out-Null
try {
    $stillPam = Join-Path $sourceRoot 'still.pam'
    Write-StillPam $stillPam
    Write-GifPamFrames -Directory $sourceRoot -FrameCount 24
    Write-VideoPpmFrames -Directory $sourceRoot -FrameCount 32

    $stillBmp = Join-Path $generatedRoot 'still.bmp'
    $stillPng = Join-Path $generatedRoot 'still.png'
    $animatedGif = Join-Path $generatedRoot 'animated.gif'
    $loopMp4 = Join-Path $generatedRoot 'loop.mp4'

    $commonStill = @(
        '-f', 'image2', '-i', $stillPam,
        '-frames:v', '1', '-map_metadata', '-1',
        '-fflags', '+bitexact', '-flags', '+bitexact', '-y'
    )
    Invoke-FFmpeg $ffmpeg ($commonStill + @($stillBmp))
    Invoke-FFmpeg $ffmpeg ($commonStill + @(
        '-compression_level', '9', '-pred', 'mixed', $stillPng))

    $gifPattern = Join-Path $sourceRoot 'gif-%02d.pam'
    Invoke-FFmpeg $ffmpeg @(
        '-framerate', '10', '-f', 'image2', '-i', $gifPattern,
        '-filter_complex',
        ('[0:v]split[a][b];[a]palettegen=reserve_transparent=1[p];' +
            '[b][p]paletteuse=dither=none:alpha_threshold=128'),
        '-frames:v', '24', '-loop', '0', '-gifflags', '+transdiff',
        '-map_metadata', '-1', '-fflags', '+bitexact',
        '-flags', '+bitexact', '-y', $animatedGif
    )

    $videoPattern = Join-Path $sourceRoot 'video-%02d.ppm'
    Invoke-FFmpeg $ffmpeg @(
        '-framerate', '10', '-f', 'image2', '-i', $videoPattern,
        '-frames:v', '32', '-an', '-c:v', 'libopenh264',
        '-profile:v', '578', '-level:v', '3.0', '-pix_fmt', 'yuv420p',
        '-b:v', '180k', '-maxrate', '180k', '-bufsize', '360k',
        '-g', '10', '-bf', '0', '-threads', '1',
        '-map_metadata', '-1', '-metadata', 'encoder=',
        '-fflags', '+bitexact', '-flags', '+bitexact',
        '-movflags', '+faststart', '-video_track_timescale', '10',
        '-y', $loopMp4
    )

    $generated = @{
        'animated.gif' = $animatedGif
        'loop.mp4' = $loopMp4
        'still.bmp' = $stillBmp
        'still.png' = $stillPng
    }
    foreach ($name in $expectedFixtures.Keys) {
        $path = $generated[$name]
        $hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $path).Hash
        $length = (Get-Item -LiteralPath $path).Length
        $expected = $expectedFixtures[$name]
        if ($length -ne $expected.Length -or $hash -ne $expected.Hash) {
            throw (
                "Generated fixture mismatch for $name`: " +
                "$length bytes, SHA-256 $hash"
            )
        }
    }

    New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
    foreach ($name in @('animated.gif', 'loop.mp4', 'still.bmp', 'still.png')) {
        Copy-Item -LiteralPath $generated[$name] `
            -Destination $OutputDirectory -Force
        $expected = $expectedFixtures[$name]
        Write-Host "$name $($expected.Length) $($expected.Hash)"
    }
}
finally {
    if (Test-Path -LiteralPath $tempRoot -PathType Container) {
        [System.IO.Directory]::Delete($tempRoot, $true)
    }
}
