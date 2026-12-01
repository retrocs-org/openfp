# Local client builds

From the repository, run:

```sh
python3 tools/build_clients.py --plan
python3 tools/build_clients.py
```

The default matrix is universal macOS, Windows x64 ZIP/MSI, AmigaOS 68040 installer
and LHA, Linux ARM64/x86_64, and tvOS simulator/device. Select a subset with
`--targets macos windows amiga`, for example. This workflow does not tag, commit,
change the version, publish, notarize or use release credentials. macOS is signed
ad hoc; the tvOS device app is unsigned and still needs a signing team for device
installation. Production releases continue to use `scripts/release.py`.

`--builds` defaults to `~/Development/builds`. Runnable clients and packages go in
`OpenFirePower/<platform>`; the Amiga installer drawer, its icon and LHA are also
directly under builds. Linux architecture folders stay flat, avoiding a collision
between the binary `openfirepower` and a drawer named `OpenFirePower` on macOS.
An existing `Windows/x64` compatibility copy is refreshed too. App bundles are
replaced whole; unrelated local files and game settings are preserved.

Every run uses a fresh isolated source snapshot with SHA-256 fingerprints. Local
server configuration, owner credentials, databases and account state are excluded.
Each target has a build log and checksums; a failed build never installs a partial
matrix. Replacement preflights file/drawer and case collisions and rolls back on
failure. Previous outputs are retained in `builds/.openfp-backups/<run>`;
`Build-info.json` records source provenance, package hashes and pending physical
tests. Keep the printed work directory for logs; remove old work/backup directories
manually when no longer needed. Use `--work /absolute/new/directory` to choose it.

## Tools and Linux builder

Use Python 3 (with Pillow for Amiga packaging), CMake, Xcode command-line tools,
MinGW-w64, msitools/wixl, the Amiga cross compiler and LHa. `--tools` defaults to
`~/Development/tools`. Packaging reuses `tools/python/bin/python` when present;
otherwise it uses the Python interpreter that launched this command. Its SDK layout is:

- `macos/SDL2/SDL2.framework` (the packaging script downloads the pinned SDK if absent)
- `windows/SDL2-2.32.10/x86_64-w64-mingw32`
- `amiga/m68k-amigaos-gcc-16.2/bin` and its `m68k-amigaos/include`
- `tvos/sdk/device` and `tvos/sdk/simulator` (the existing script builds pinned SDL)

On macOS, Linux targets run in the explicitly selected local Lima VM, default
`ofp-build`, under `--lima-home ~/Development/tools/linux/lima`. The command starts
that VM only if stopped and stops it afterwards only when it started it. It never
uses SSH to a dedicated game server and never creates or changes another VM.
Prepare this disposable builder with CMake, GCC, pkg-config, SDL2 development
files, libcurl development files and Python 3. An ARM64 Debian/Ubuntu builder also
needs an x86_64 cross compiler, target SDL2/libcurl development libraries and
`qemu-user` to smoke-test x86_64 output. Configure multiarch repositories for that
builder's distribution; the command does not modify its package sources.

On native Linux, Linux builds run locally. ARM64-to-x86_64 uses the supplied
cross-toolchain file; other cross directions require a native builder. Packages
are smoke-tested with dummy SDL drivers, using QEMU for cross-built x86_64. macOS
packages receive signature, universal-architecture and native smoke checks. ZIP
CRC and every package's checksum are checked; Amiga LHA headers/CRC are checked.
Windows runtime, physical Apple TV, and physical Amiga checks remain separate.
