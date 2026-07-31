[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string] $Configuration = 'Release',
    [switch] $Clean,
    [switch] $SkipTests
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$workspace = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$solutionFiles = @(Get-ChildItem -LiteralPath $workspace -Filter '*.sln' -File)
$componentFolders = @(
    Get-ChildItem -LiteralPath (Join-Path $workspace 'src') -Directory |
        Where-Object { $_.Name -like 'foo_*' }
)
if ($solutionFiles.Count -ne 1 -or $componentFolders.Count -ne 1) {
    throw 'Expected exactly one solution and one src\foo_* component folder.'
}
$solution = $solutionFiles[0].FullName
$component = $componentFolders[0].Name
$packages = Join-Path $workspace 'packages'
$stageRoot = Join-Path $packages 'stage'

function Find-MSBuild {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} `
        'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $path = & $vswhere -latest -products * `
            -requires Microsoft.Component.MSBuild `
            -find 'MSBuild\**\Bin\MSBuild.exe' |
            Select-Object -First 1
        if ($path) {
            return $path
        }
    }
    $known = @(
        (Join-Path ${env:ProgramFiles} `
            'Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe'),
        (Join-Path ${env:ProgramFiles(x86)} `
            'Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe')
    )
    foreach ($path in $known) {
        if (Test-Path -LiteralPath $path) {
            return $path
        }
    }
    throw 'MSBuild was not found. See README.md for required C++ build tools.'
}

function Assert-WorkspacePath([string] $Path) {
    $resolved = [System.IO.Path]::GetFullPath($Path)
    $boundary = $workspace
    if (-not $boundary.EndsWith(
        [string][System.IO.Path]::DirectorySeparatorChar,
        [System.StringComparison]::Ordinal)) {
        $boundary += [System.IO.Path]::DirectorySeparatorChar
    }
    $insideWorkspace =
        $resolved.Equals(
            $workspace,
            [System.StringComparison]::OrdinalIgnoreCase) -or
        $resolved.StartsWith(
            $boundary,
            [System.StringComparison]::OrdinalIgnoreCase)
    if (-not $insideWorkspace) {
        throw "Refusing to modify a path outside the repository: $resolved"
    }
    return $resolved
}

$msbuild = Find-MSBuild
if ($Clean) {
    & $msbuild $solution /m /t:Clean `
        /p:Configuration=$Configuration /p:Platform=x64 `
        /p:PlatformToolset=v143
    if ($LASTEXITCODE -ne 0) {
        throw "Clean failed with exit code $LASTEXITCODE."
    }
}

& $msbuild $solution /m /t:Build `
    /p:Configuration=$Configuration /p:Platform=x64 `
    /p:PlatformToolset=v143
if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE."
}

if (-not $SkipTests) {
    & (Join-Path $PSScriptRoot 'test-layouts.ps1') `
        -Configuration $Configuration
    if ($LASTEXITCODE -ne 0) {
        throw "Tests failed with exit code $LASTEXITCODE."
    }
}

New-Item -ItemType Directory -Path $packages -Force | Out-Null
$stage = Assert-WorkspacePath (Join-Path $stageRoot $component)
if (Test-Path -LiteralPath $stage) {
    Remove-Item -LiteralPath $stage -Recurse -Force
}
$x64 = Join-Path $stage 'x64'
New-Item -ItemType Directory -Path $x64 -Force | Out-Null

$dll = Join-Path $workspace `
    "build\x64\$Configuration\$component\$component.dll"
if (-not (Test-Path -LiteralPath $dll)) {
    throw "Missing build output: $dll"
}
Copy-Item -LiteralPath $dll -Destination $x64 -Force

$zip = Assert-WorkspacePath (Join-Path $packages "$component.zip")
$package = Assert-WorkspacePath (
    Join-Path $packages "$component.fb2k-component"
)
if (Test-Path -LiteralPath $zip) {
    Remove-Item -LiteralPath $zip -Force
}
if (Test-Path -LiteralPath $package) {
    Remove-Item -LiteralPath $package -Force
}
Compress-Archive -Path (Join-Path $stage '*') `
    -DestinationPath $zip -CompressionLevel Optimal
Move-Item -LiteralPath $zip -Destination $package

$hash = (Get-FileHash -LiteralPath $package -Algorithm SHA256).Hash
"$hash  $component.fb2k-component" |
    Set-Content -LiteralPath (Join-Path $packages 'SHA256SUMS.txt') `
        -Encoding ascii

& (Join-Path $PSScriptRoot 'audit-package.ps1') `
    -Configuration $Configuration
if ($LASTEXITCODE -ne 0) {
    throw "Package audit failed with exit code $LASTEXITCODE."
}
Write-Host "Created $package"
Write-Host "SHA-256 $hash"
