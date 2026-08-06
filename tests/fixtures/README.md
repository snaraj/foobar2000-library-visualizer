# Test fixture provenance

The four decoder fixtures are repository-owned synthetic media generated from
pixel formulas in `scripts/generate-media-fixtures.ps1`. They use no source
image, recording, font, album art, or other third-party creative asset. The
generator and its generated fixture output are licensed under the repository's
MIT license and retain Samuel Naranjo's copyright notice.

The fixture files are test-only and are never included in the installed
`.fb2k-component` package.

## Reproducible tool lock

The generator accepts only this pinned LGPL FFmpeg build:

- version: `n7.1.5-12-g1fdbca85aa-20260802`;
- provider: BtbN's Windows builds, which the official FFmpeg download page
  lists as a Windows binary provider;
- immutable release: `autobuild-2026-08-02-13-17`;
- archive: `ffmpeg-n7.1.5-12-g1fdbca85aa-win64-lgpl-shared-7.1.zip`;
- archive SHA-256:
  `D6EE8483151EA2A9A374207402F7DBD18D954279CFF41082D021086AC80BDCF7`;
- archive URL:
  `https://github.com/BtbN/FFmpeg-Builds/releases/download/autobuild-2026-08-02-13-17/ffmpeg-n7.1.5-12-g1fdbca85aa-win64-lgpl-shared-7.1.zip`.

FFmpeg is an external generation tool, licensed separately under LGPL 2.1 or
later for this build. It is not vendored, linked into the component, or shipped
in the package. See `https://ffmpeg.org/legal.html` and
`https://github.com/BtbN/FFmpeg-Builds`.
The pinned build's software H.264 encoder is Cisco OpenH264, licensed under the
BSD 2-Clause license. It is also generation-only and is not shipped. See
`https://github.com/cisco/openh264/blob/master/LICENSE`.

After verifying the archive hash and extracting it, reproduce the files with:

```powershell
.\scripts\generate-media-fixtures.ps1 `
  -FFmpegPath C:\path\to\ffmpeg\bin\ffmpeg.exe
```

The script stages every output, rejects a different FFmpeg version, rejects any
byte or length drift, and only then replaces the four fixture files.
`scripts/test-media-fixtures.ps1` verifies `SHA256SUMS.txt` before building or
running a decoder. A deliberate visual or format change therefore requires an
explicit generator, manifest, and documentation review.

## Generated content and coverage

| File | Bytes | SHA-256 | Synthetic content and test role |
|---|---:|---|---|
| `animated.gif` | 34894 | `9805AA5F3756D04186E2013EC4CE5030CCDAA28A137AC785C872222AFCBE0110` | 24 formula-generated 192×96 RGBA frames at 10 fps; transparency, pacing, compositing, and loop coverage |
| `loop.mp4` | 73696 | `CBC078848340CDB9DAA470F6725075803AD2DE347AA856EDC4494DB159C11C27` | 32 unique formula-generated 160×90 frames at 10 fps; single-threaded constrained-baseline OpenH264 in an MP4 container for Media Foundation H.264 decode and repeated end-of-stream rewind |
| `still.bmp` | 73782 | `D66263638B586AC0E65C1344083F0AD3B534BE280D7F656D893A2C26D7B9CD4B` | Formula-generated 192×96 still for uncompressed raster decode and scaling |
| `still.png` | 677 | `FA59D11B11C9FE572B9B9803FD096ACC140E036227513AAE37F2F47A302268D4` | The same formula-generated RGBA still for PNG signature routing, decode, and scaled draw with alpha-bearing pixels |

The production gate additionally creates its APNG, WebP, misleading-suffix,
malformed/replacement, and reparse-path inputs from embedded or local synthetic
bytes. None of those temporary files has an external creative source.
