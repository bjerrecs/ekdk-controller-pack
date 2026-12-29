# Updates

Users load `EKDKReference.dll`, the loader. It follows the FlightStrips loader: look for a
new version when EuroScope starts, ask with OK and Cancel, download the core, and load it.
Unlike FlightStrips, Cancel or a failed download keeps the installed version running.

```text
EKDKReference.dll                         the loader
versions/1.3.0/EKDKReferenceCore.dll      downloaded cores, newest usable one is loaded
data/airac/20270101000000.json            downloaded approach data
```

## What the loader does

1. Reads the 20 most recent releases of this repository from the GitHub API. Drafts,
   prereleases and other tags are ignored; `vMAJOR.MINOR.PATCH` is a plugin version.
2. Installs newer approach data (`airac-*` releases) without asking, see [DATA.md](DATA.md).
3. For a version newer than the installed one, reads `manifest.json` from the release. The
   release workflow uploads it last, so a half-published release is never offered.
4. Asks. On OK it downloads `EKDKReferenceCore.dll`, checks its SHA-256 and that it is an
   x86 DLL, writes it to a staging folder, reads it back, and renames the folder into place.
5. Loads the newest core that starts. A damaged copy is skipped and downloaded again.

A file lock prevents two EuroScope sessions from updating at once. Requests are HTTPS only,
with size limits, short timeouts and a 15-second deadline each. They run at startup, so a
bad connection can delay it briefly. A running session is never changed.

The hash guards against damaged downloads. Trust comes from HTTPS and access to this
repository; the DLLs are not code signed.

## Limits

- The loader cannot replace itself. A change in `src/loader` or to the exported entry
  points needs users to download `EKDKReference.dll` again: say so in the release notes.
- New cores must keep working with loaders already installed.
- A crash inside a core cannot be recovered. Users can delete that folder in `versions`.
- Loaders from 1.2.0 and older look in another repository and must be replaced once.

`tests/update_tests.cpp` covers versions, first install, OK and Cancel, hash mismatch,
offline start, damaged copies, downgrades and approach data with a simulated GitHub.
