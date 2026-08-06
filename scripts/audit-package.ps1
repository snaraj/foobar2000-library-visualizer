[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string] $Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$workspace = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$componentFolders = @(
    Get-ChildItem -LiteralPath (Join-Path $workspace 'src') -Directory |
        Where-Object { $_.Name -like 'foo_*' }
)
if ($componentFolders.Count -ne 1) {
    throw 'Expected exactly one src\foo_* component folder.'
}
$component = $componentFolders[0].Name
$componentSource = Join-Path $componentFolders[0].FullName 'component.cpp'
if (-not (Test-Path -LiteralPath $componentSource -PathType Leaf)) {
    throw "Missing component declaration: $componentSource"
}
$versionMatch = [regex]::Match(
    (Get-Content -LiteralPath $componentSource -Raw),
    'DECLARE_COMPONENT_VERSION\s*\(\s*"[^"]*"\s*,\s*"' +
        '(?<version>0\.\d+\.\d+)"'
)
if (-not $versionMatch.Success) {
    throw 'Could not read the declared component version from component.cpp.'
}
$declaredVersion = $versionMatch.Groups['version'].Value
$releaseVersion = '0.3.2'
if ($declaredVersion -cne $releaseVersion) {
    throw "This release audit expects component version $releaseVersion; " +
        "component.cpp declares $declaredVersion."
}
$readme = Join-Path $workspace 'README.md'
$changelog = Join-Path $workspace 'CHANGELOG.md'
$readmeText = Get-Content -LiteralPath $readme -Raw
$changelogText = Get-Content -LiteralPath $changelog -Raw
$escapedReleaseVersion = [regex]::Escape($releaseVersion)
if ($readmeText -notmatch
        "(?im)prerelease documentation for\s+$escapedReleaseVersion\b" -or
    $changelogText -notmatch
        "(?m)^##\s+$escapedReleaseVersion\b") {
    throw 'component.cpp, README.md, and CHANGELOG.md must all identify release 0.3.2.'
}
$retiredCurrentUiLabels = @(
    'CD Binder',
    'Cover Flow',
    'Collector Shelf',
    'Spotlight',
    'Smooth cover transitions',
    'Smooth transitions',
    'Artwork opacity',
    'Album-art opacity',
    'Backdrop opacity',
    'Album material',
    'Album-derived material',
    'Hovered album title scroll delay'
)
$requiredCurrentUiLabels = @(
    'Single Cover',
    'Mosaic Wall',
    'Album artwork',
    'Custom image or video',
    'Artwork blur',
    'Glass strength',
    'Tint',
    'Dark overlay'
    'Album cover size'
    'Artwork frame'
    'Border weight'
    'Cast shadow'
    'Columns'
    'Title scroll delay'
    'Play selected album from this track'
    'Play selected album'
    'foobar2000 actions...'
    'LIBRARY REFRESH UNAVAILABLE'
)
$caseSensitiveCurrentUiLabels = @(
    'foobar2000 actions...'
)
$currentUiSourceFiles = @(
    (Join-Path $componentFolders[0].FullName 'library_visualizer_panel.cpp'),
    (Join-Path $workspace 'src\shared\library_menu_policy.h')
)
$currentUiSourceText = ($currentUiSourceFiles | ForEach-Object {
    Get-Content -LiteralPath $_ -Raw
}) -join "`n"
foreach ($label in $retiredCurrentUiLabels) {
    $literalPattern = '(?i)(?:L|u8)?"[^"\r\n]*' +
        [regex]::Escape($label) + '[^"\r\n]*"'
    if ($currentUiSourceText -match $literalPattern) {
        throw "Retired current-facing UI label remains in source: $label"
    }
}
foreach ($label in $requiredCurrentUiLabels) {
    $literalPattern = '(?i)(?:L|u8)?"[^"\r\n]*' +
        [regex]::Escape($label) + '[^"\r\n]*"'
    if ($currentUiSourceText -notmatch $literalPattern) {
        throw "Required current-facing UI label is missing from source: $label"
    }
}
foreach ($label in $caseSensitiveCurrentUiLabels) {
    $literalPattern = '(?:L|u8)?"' +
        [regex]::Escape($label) + '"'
    if ($currentUiSourceText -notmatch $literalPattern) {
        throw "Case-sensitive current-facing UI label is missing from source: $label"
    }
}
$builtDll = Join-Path $workspace `
    "build\x64\$Configuration\$component\$component.dll"
$package = Join-Path $workspace "packages\$component.fb2k-component"
$checksums = Join-Path $workspace 'packages\SHA256SUMS.txt'
if (-not (Test-Path -LiteralPath $package)) {
    throw 'Package the component before running the audit.'
}
if (-not (Get-Command tar -ErrorAction SilentlyContinue)) {
    throw 'tar.exe is required to inspect .fb2k-component packages.'
}

$entries = @(tar -tf $package)
$expected = "x64/$component.dll"
if ($LASTEXITCODE -ne 0 -or $entries.Count -ne 1 -or $entries[0] -ne $expected) {
    throw "Unexpected package layout. Expected only: $expected"
}

$auditTemp = $null
try {
    $auditTemp = Join-Path ([System.IO.Path]::GetTempPath()) `
        ('foobar-component-audit-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $auditTemp | Out-Null
    & tar -xf $package -C $auditTemp
    if ($LASTEXITCODE -ne 0) {
        throw 'Could not extract the packaged component for auditing.'
    }
    $dll = Join-Path $auditTemp "x64\$component.dll"
    if (-not (Test-Path -LiteralPath $dll)) {
        throw "The packaged DLL is missing: $expected"
    }
    $dllBytes = [System.IO.File]::ReadAllBytes($dll)
    $binaryText = [System.Text.Encoding]::ASCII.GetString($dllBytes)
    $binaryUtf16Text = [System.Text.Encoding]::Unicode.GetString($dllBytes)
    if ($binaryText.IndexOf(
            $declaredVersion + [char]0,
            [System.StringComparison]::Ordinal) -lt 0) {
        throw "Packaged DLL does not embed the source-declared component " +
            "version $declaredVersion."
    }
    foreach ($label in $retiredCurrentUiLabels) {
        $asciiFound = $binaryText.IndexOf(
            $label,
            [System.StringComparison]::OrdinalIgnoreCase) -ge 0
        $utf16Found = $binaryUtf16Text.IndexOf(
            $label,
            [System.StringComparison]::OrdinalIgnoreCase) -ge 0
        if ($asciiFound -or $utf16Found) {
            throw "Packaged DLL contains retired current-facing UI label: $label"
        }
    }
    foreach ($label in $requiredCurrentUiLabels) {
        $asciiFound = $binaryText.IndexOf(
            $label,
            [System.StringComparison]::OrdinalIgnoreCase) -ge 0
        $utf16Found = $binaryUtf16Text.IndexOf(
            $label,
            [System.StringComparison]::OrdinalIgnoreCase) -ge 0
        if (-not $asciiFound -and -not $utf16Found) {
            throw "Packaged DLL is missing current-facing UI label: $label"
        }
    }
    foreach ($label in $caseSensitiveCurrentUiLabels) {
        $asciiFound = $binaryText.IndexOf(
            $label,
            [System.StringComparison]::Ordinal) -ge 0
        $utf16Found = $binaryUtf16Text.IndexOf(
            $label,
            [System.StringComparison]::Ordinal) -ge 0
        if (-not $asciiFound -and -not $utf16Found) {
            throw "Packaged DLL is missing case-sensitive UI label: $label"
        }
    }
    if (Test-Path -LiteralPath $builtDll) {
        $builtHash = (Get-FileHash -LiteralPath $builtDll -Algorithm SHA256).Hash
        $packagedHash = (Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash
        if ($builtHash -ne $packagedHash) {
            throw 'The packaged DLL does not match the current build DLL.'
        }
    }

$vswhere = Join-Path ${env:ProgramFiles(x86)} `
    'Microsoft Visual Studio\Installer\vswhere.exe'
$dumpbin = $null
if (Test-Path -LiteralPath $vswhere) {
    $dumpbin = & $vswhere -latest -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
        -find 'VC\Tools\MSVC\**\bin\Hostx64\x64\dumpbin.exe' |
        Select-Object -First 1
}
if (-not $dumpbin) {
    throw 'dumpbin.exe was not found.'
}

$headers = & $dumpbin /headers $dll
$headerText = $headers -join "`n"
if ($headerText -notmatch '8664 machine \(x64\)') {
    throw 'The component DLL is not x64.'
}
$requiredPeProtections = @(
    'High Entropy Virtual Addresses',
    'Dynamic base',
    'NX compatible'
)
foreach ($protection in $requiredPeProtections) {
    if ($headerText -notmatch [regex]::Escape($protection)) {
        throw "Packaged DLL is missing required PE protection: $protection"
    }
}
$loadConfig = (& $dumpbin /loadconfig $dll) -join "`n"
$securityCookie = [regex]::Match(
    $loadConfig,
    '(?im)^\s*(?<address>[0-9a-f]{16})\s+Security Cookie\s*$')
if (-not $securityCookie.Success -or
    [Convert]::ToUInt64(
        $securityCookie.Groups['address'].Value, 16) -eq 0) {
    throw 'Packaged DLL is missing a nonzero compiler security cookie.'
}
$exports = & $dumpbin /exports $dll
if (($exports -join "`n") -notmatch 'foobar2000_get_interface') {
    throw 'Required foobar2000_get_interface export is missing.'
}

$allowed = @(
    'shared.dll',
    'gdiplus.dll',
    # Direct2D is an in-box Windows runtime used by the hardware-first HWND
    # compositor; no redistributable or third-party renderer is packaged.
    'd2d1.dll',
    # DirectWrite renders all hardware-path toolbar/header/row text without a
    # CPU scene bitmap. It is also an in-box Windows runtime.
    'dwrite.dll',
    # WIC is activated through COM, so its only direct import is OLE32.
    # WindowsCodecs.dll remains an in-box COM server rather than a bundled
    # runtime dependency.
    'ole32.dll',
    # Signature-routed media paths and GIF memory streams use in-box SHLWAPI.
    'SHLWAPI.dll',
    # Media Foundation supplies asynchronous video source resolution/decoding.
    # These imports are present once the video facade is retained by the panel.
    'MFPlat.dll',
    'MFReadWrite.dll',
    # Win32 text, clipping, and the direct-paint fallback use GDI. This is a
    # Windows system DLL, not a redistributable or third-party dependency.
    'GDI32.dll',
    'KERNEL32.dll',
    'USER32.dll',
    'MSVCP140.dll',
    'VCRUNTIME140_1.dll',
    'VCRUNTIME140.dll'
)
$dependencies = & $dumpbin /dependents $dll
$unexpected = @()
foreach ($line in $dependencies) {
    if ($line -match '^\s+([A-Za-z0-9_.-]+\.dll)\s*$') {
        $name = $Matches[1]
        if ($name -notlike 'api-ms-win-crt-*.dll' -and
            $name -notin $allowed) {
            $unexpected += $name
        }
    }
}
if ($unexpected.Count -gt 0) {
    throw "Unexpected runtime dependencies: $($unexpected -join ', ')"
}

$binaryAscii = [System.Text.Encoding]::ASCII.GetString(
    [System.IO.File]::ReadAllBytes($dll))
if ($binaryAscii -match
        '(?i)[A-Z]:\\[^\x00\r\n]{1,1024}\.pdb') {
    throw 'Release DLL debug data contains an absolute PDB path.'
}

$hash = (Get-FileHash -LiteralPath $package -Algorithm SHA256).Hash
if (-not (Test-Path -LiteralPath $checksums)) {
    throw 'packages\SHA256SUMS.txt is missing.'
}
$checksumLine = (Get-Content -LiteralPath $checksums -Raw).Trim()
$expectedChecksumLine = "$hash  $component.fb2k-component"
if ($checksumLine -cne $expectedChecksumLine) {
    throw 'SHA256SUMS.txt does not match the packaged component.'
}
Write-Host "Audit passed: $component"
Write-Host 'Architecture: x64'
Write-Host 'Export: foobar2000_get_interface'
Write-Host "Component version: $declaredVersion"
Write-Host 'PE protections: high-entropy ASLR, dynamic base, DEP, and security cookie'
Write-Host 'UI vocabulary: artwork sizing, frames, columns, title-scroll timing, and root foobar2000 actions present; retired labels absent'
Write-Host "Package entry: $expected"
Write-Host "SHA-256: $hash"
}
finally {
    if ($auditTemp -and (Test-Path -LiteralPath $auditTemp)) {
        [System.IO.Directory]::Delete($auditTemp, $true)
    }
}
