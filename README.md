# EKDK Controller Pack

EuroScope plugin for quick tactical lookup in Copenhagen FIR on VATSIM: runways, approach
fixes, altitudes, ILS frequencies, wind and local procedures.

**[Documentation](https://bjerrecs.github.io/ekdk-controller-pack/)** ·
**[Download](https://github.com/bjerrecs/ekdk-controller-pack/releases/latest/download/EKDKReference.dll)** ·
[Release notes](https://github.com/bjerrecs/ekdk-controller-pack/releases)

![The bar, ground layout, wind rose and approach on the scope](docs/src/assets/overview.png)

For VATSIM simulation only. Not for real-world navigation.

## How it fits together

| Path | Contents |
| --- | --- |
| `src/loader` | `EKDKReference.dll`, the file users load. Asks before updating, then starts the newest core. See [UPDATES.md](UPDATES.md) |
| `src/core` | `EKDKReferenceCore.dll`, the plugin itself |
| `data` | Airports, approaches and procedures built into the core. See [DATA.md](DATA.md) |
| `scripts` | Data generation, SDK download and packaging |
| `docs` | The documentation site (Astro Starlight), published to GitHub Pages |

## Build

Needs Visual Studio 2022 with C++, CMake 3.24 or later, and Node 22 or later for the data tests.

```powershell
powershell -File scripts/fetch-sdk.ps1
cmake -S . -B build -A Win32
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
powershell -File scripts/package.ps1   # files in build/release-files
npm ci; npm test
```

The SDK script downloads checksum-pinned EuroScope SDK files, which are not committed. Use
`-DEUROSCOPE_SDK=<folder>` to supply your own.

The tests use a stand-in for EuroScope and real Windows drawing. They do not prove that the
plugin works in a running EuroScope, so load it there before releasing.

## Release

1. Commit to `main` with `feat:` or `fix:`. Release Please keeps a release pull request open
   with the next version and changelog.
2. Merge that pull request. The release is tagged and built, and the files are attached.
3. Users are asked to update the next time they start EuroScope.

Changes to the documentation are published when they reach `main`, without a release. New
approach data can be released without a new version, see [DATA.md](DATA.md).

## Third-party material

See [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
