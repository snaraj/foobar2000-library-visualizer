# Publication and version-control plan

This repository is prepared for independent source publication and automated,
tag-gated binary releases. Each component keeps its own history and release.

## Repository boundary

Ship this component as its own repository. Do not add a shared runtime or a
cross-component source dependency. Commit the component source, projects,
tests, scripts, `build-dependencies.lock.json`, documentation, `LICENSE`, and
`vendor/THIRD_PARTY_NOTICES.md`.

Do not commit:

- `vendor/foobar2000-sdk/` or `vendor/wtl-10.1.0/`;
- `vendor/.downloads/`, compiler output, packages, PDBs, or local test output;
- personal foobar2000 configuration, diagnostic logs, music, artwork, or
  custom background media.

`build-dependencies.lock.json` is the sole build-dependency declaration.
`scripts/bootstrap-dependencies.ps1` validates that manifest, recreates the
excluded build dependencies from upstream archives, and rejects any archive
whose SHA-256 does not match:

- foobar2000 SDK 2025-03-07:
  `CCDA3C5840E66E0E28A7E4FE36407C4E78581AA30C40C362A188FCBAAE799A3E`
- WTL 10.1.0 NuGet package:
  `28AABECF3F32CA6299E94F3D41043058114D8C341E47B3D9117DFE95DA6AF37D`

On a clean clone or in CI, run:

```powershell
.\scripts\bootstrap-dependencies.ps1
```

Bootstrap requires 7-Zip 19 or newer. The script resolves `7z.exe` or
`7zz.exe` from `PATH`, then checks the standard Windows 7-Zip installation
directories. It uses that extractor for both the SDK `.7z` and WTL `.nupkg`;
the downloaded bytes are still rejected unless they match the lock SHA-256.

With no cache setting, the script keeps downloads in the ignored
`vendor/.downloads/` directory and extracts real dependency directories under
`vendor/`. This is the portable, repository-local CI behavior.

For local development across several independent component repositories, point
the script at an external developer-tools root:

```powershell
$env:FOOBAR2000_DEV_TOOLS_ROOT = 'D:\foobar2000-dev-tools'
.\scripts\bootstrap-dependencies.ps1
```

or use the one-run override:

```powershell
.\scripts\bootstrap-dependencies.ps1 `
    -CacheRoot 'D:\foobar2000-dev-tools'
```

The configured root must be a short, non-root local path outside the
repository; UNC shares cannot back Windows directory junctions. Archives are
shared by their locked SHA-256. Installed dependencies are isolated under a
path-hash-specific cache for each repository and lock-manifest identity, so
concurrent builds from different repositories cannot share mutable install
trees. Only `vendor/foobar2000-sdk` and `vendor/wtl-10.1.0` become directory
junctions; `vendor/` itself remains a real directory.

Every installed tree carries a manifest-identity stamp. The bootstrap refuses
an unstamped tree, a mismatched stamp, an unexpected reparse point, or a
junction aimed at another cache instead of deleting or silently replacing it.
The first run of this policy therefore does not migrate an older local
`vendor/` tree automatically: review and remove or relocate that tree
explicitly, then rerun the bootstrap. `-RefreshArchives` refreshes only the
archive cache, and a download is hash-validated before its atomic cache move.

Update a dependency only in a dedicated review that changes the lock URL,
version, archive filename, install directory, required-file set, expected hash,
notices, and tested compatibility together.

## Version policy before 1.0

Use `0.MINOR.PATCH`. Increment `PATCH` for compatible fixes and performance
work. Increment `MINOR` for a new user-facing capability or an intentional
configuration/API break. Keep the component declaration, package metadata,
README, and top changelog entry on the same version.

Keep `main` releasable. Use short-lived branches and pull requests; require the
Windows release gate before merging. A squash merge keeps each independent
component history readable. Tag only tested release commits as `v0.x.y`.

## Continuous integration

`.github/workflows/build.yml` is the non-publishing branch and pull-request
gate. It:

1. uses the `windows-2022` runner for exact Visual Studio 2022/MSVC v143 parity
   with the documented local toolchain and read-only repository permissions;
2. pins every action to an immutable full commit SHA;
3. restores the hash-pinned SDK and WTL;
4. builds Release x64, runs deterministic tests, and packages the component;
5. audits the package and uploads only the component plus `SHA256SUMS.txt` as a
   short-lived Actions artifact.

`.github/workflows/release.yml` is separate and runs only for `v0.x.y` tags. It
validates the tag against `DECLARE_COMPONENT_VERSION`, rebuilds and audits from
the tagged source, and gives only that job the release, identity-token, and
attestation permissions it needs. Before publication, GitHub records a build
provenance attestation for the audited `.fb2k-component` and
`SHA256SUMS.txt`. The runner's GitHub CLI creates a prerelease containing
exactly those two files. If the workflow is rerun after that release exists, it
downloads both assets and performs a byte-for-byte SHA-256 comparison.
Identical assets are a no-op; a missing, extra, or different asset fails closed
and requires a new patch tag. Published assets are never clobbered.

Release assets are not Authenticode-signed until the project has an approved
code-signing identity and protected signing service. Do not add an exportable
certificate or private key to the repository or Actions secrets.

Neither workflow installs into foobar2000 or contacts lyric or metadata
providers. Keep live-provider, 4K/DPI, animation, resize, rapid-skip, and menu
checks in the documented manual release pass.

Protect `main` with the release-gate job as a required check. Enable secret
scanning and dependency alerts when the repository is created. Review action
updates deliberately and replace the pinned SHA only after checking the
upstream release.

## Release procedure

1. update version text, changelog, README, and release checklist;
2. run the complete local Release, package-audit, performance, media, and
   installed-foobar test matrix;
3. merge only after CI succeeds;
4. tag the exact commit as the matching `v0.x.y` and push the tag;
5. confirm the tag workflow rebuilt and audited the package and attached the
   `.fb2k-component` and `SHA256SUMS.txt` to the GitHub Release, then verify the
   GitHub provenance attestation for both assets.

Do not upload the SDK/WTL trees or other local build output as release assets.
Do not move a tag after publication; publish a new patch version instead.

## Primary references

- <https://www.foobar2000.org/SDK>
- <https://www.foobar2000.org/changelog-sdk>
- <https://github.com/Win32-WTL/WTL>
- <https://docs.github.com/en/actions/reference/security/secure-use>
- <https://docs.github.com/en/actions/concepts/workflows-and-actions/workflow-artifacts>
- <https://docs.github.com/en/repositories/releasing-projects-on-github/about-releases>
