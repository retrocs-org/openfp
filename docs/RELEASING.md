# Releasing OpenFP

Use Python 3.9 or newer from the project root. `scripts/release.py` builds once,
records the exact packages, and uploads those same bytes after review.
OpenFP remains **0.1** until a version change is explicitly agreed. Preparation
and testing do not publish a release.

## Release rules

- Use the version as the tag: **`0.1`**, without a `v` prefix. This is also the
  default. The public release title is the exact tag.
- GitHub and GitLab receive the **same annotated tag object and source commit**.
  Published tags are never moved, force-pushed or recreated.
- Publish a **normal, latest release**. GitHub is finalized with `draft: false`,
  `prerelease: false` and `make_latest: "true"`; its latest endpoint is checked.
  GitLab receives a current release date, is checked against its latest permalink,
  and must not be an upcoming release. There is no experimental-release option.
- Finish and commit source, documentation, website information, changelog and
  release notes before the production build. Publication requires the exact
  prepared commit, tracked release inputs and a clean checkout.
- Source pushes are separate from release publication. The tool does not create
  repositories, deploy the website, overwrite conflicting assets, or roll back a
  completed destination when another destination fails.
- Portable checks do not certify native runtime compatibility. Test the actual
  clients and installers before publishing.

## Public assets

The complete default matrix contains nine packages and nine individual checksum
files. For 0.1 the package names are:

```text
openfp-client-macos-universal-0.1.zip
openfp-client-macos-universal-0.1.dmg
openfp-client-windows-x86_64-0.1.zip
openfp-client-windows-x86_64-0.1.msi
openfp-client-linux-x86_64-0.1.tar.gz
openfp-client-linux-aarch64-0.1.tar.gz
openfp-server-linux-x86_64-0.1.tar.gz
openfp-server-linux-aarch64-0.1.tar.gz
openfp-client-amigaos-m68k-0.1.lha
```

Each has a `.sha256` sidecar containing the SHA-256 digest, two spaces, the exact
basename and a newline. GitHub and GitLab use identical package and checksum
bytes. GitLab serves verified generic-package files through release asset links.

Only these packages and sidecars are attached. Use the hosts' automatic tagged
source archives. Do not attach another source archive, website bundle, Aminet
readme, aggregate checksum file, logs, manifests or build records. Apple TV is a
preview outside this matrix; a separate higher-colour Amiga edition is deferred.
The current Amiga package contains the ECS client.
It also stages the unpacked Workbench installer, drawer/Install icons and a
checked LHA/checksum/readme copy beside the configured project builds folder.
With the default configuration, open `~/Development/builds/OpenFirePower/Install`;
the drawer icon and archive/checksum are directly under `~/Development/builds/`.
The `ECS/` test clients include Workbench launcher icons. Release verification
compares the installer icons, scripts and binaries against the archive and
ready build before recording the target.
Amiga archives must also pass the generic-level-0/slash-path check in
`scripts/amiga_archive.py`. Staging and release validation reject old `0xFF`
pathname headers even when their SHA-256 sidecars match. Do not repair a
published asset in place; rebuild, verify contents with the intended extractors,
and follow the normal release workflow.

Run the archive regressions with:

```sh
python3 -m unittest discover -s tests -p 'test_release_amiga*.py'
```

Set `LHA` to a writing Unix LHa executable and
`OFP_OLHA` to a host build of OLHa to compare complete extracted trees and file
contents with both readers. This does not replace testing the actual Amiga
extractor binary on the release runtime.



## Local configuration

The tool reads `OFP_RELEASE_CONFIG`, an explicit `--config`, or the shared project
configuration at `~/Development/tools/git-release/projects/openfp.json`. If that
file does not exist, it falls back to `work/release-config.json`.
[The example configuration](../examples/release-config.json) describes repository
URLs, build locations, targets, signing, Aminet contact and credential selectors.
Keep real machine paths and private destination or credential configuration
outside the checkout. Never put token values or passwords in JSON or commands.

Normal test-ready binaries go under the configured `builds` directory and full
packages under `packages`, separated by platform. Additional toolchains belong
under `tools` unless supplied by the operating system or Homebrew. See
[BUILDING.md](BUILDING.md) for platform dependencies.

The default release assets go in `<packages>/Release/0.1/`; release records go
in the configured `work` directory, normally `work/release/`. A fresh `--output`
puts public assets directly in that directory and all release state in its
`release/` child. In-tree output must use a named `outputs/` subdirectory;
`outputs/release` itself is reserved. Use the same configuration and output
throughout a release.

The default targets are `macos`, `windows`, `amiga`, `linux-x86_64` and
`linux-aarch64`. macOS signing checks require a Mac. Linux packaging requires a
matching native host unless `target_settings` supplies a build wrapper. Wrappers
must return the complete ready binaries and packages expected by the target;
setting a wrapper does not waive content or fingerprint checks. A one-command
full build needs all target toolchains/build hosts configured first.

macOS supports ad-hoc signatures for testing, or Developer ID signing and
notarization using an existing keychain profile. Configure `macos.identity`,
`macos.notary_profile` and `macos.require_notarization` for production distribution.
Windows packaging creates a portable ZIP and MSI; Authenticode signing is not
currently performed. No hosted CI job is required by this workflow.

## Notes and changelog

`CHANGELOG.md` holds the game and dedicated-server version history.
[`public-website/CHANGELOG.md`](../public-website/CHANGELOG.md) separately records
website, account-service and listing/API changes, using the same release versions.
Record web-specific details there and update both histories for shared changes.

`docs/RELEASE-NOTES.md` supplies the current application overview and publication
description, in this order:

1. `# OpenFP 0.1` and a short description.
2. `## Features`: a summary of the whole game.
3. `## Installation`: versioned downloads, requirements and documentation links.
4. `## Source and licence`: repository, exact tagged source and licence.
5. `## Version changelog`: the **complete, unchanged current-version section**
   from `CHANGELOG.md`, including its version heading and subsections.

Older version sections stay in the changelog, outside the current release notes.
The first release describes its initial features, not pre-release fixes. Avoid
private paths, credentials, internal development notes and unverified performance
claims. The tool checks the version heading, section order and full matching
changelog before preparation and publication. Do not use an “In development”
placeholder as the published description.

## Build, check and prepare

These commands build and inspect a new candidate without uploading:

```sh
python3 scripts/release.py plan
python3 scripts/release.py build --output outputs/release-0.1-test --verbose
python3 scripts/release.py check --output outputs/release-0.1-test
python3 scripts/release.py prepare --output outputs/release-0.1-test \
  --tag 0.1 --notes docs/RELEASE-NOTES.md
```

`plan` prints commands without executing them. `build` checks tools, runs portable
release and core tests, builds the selected targets, verifies packages and records
hashes. `--targets windows,amiga` can build a subset; `check` and `prepare` need
records for the complete configured matrix. Matching records from earlier target
builds may be reused only while all source inputs and build settings still match.

Build output shows each command's elapsed time and final package sizes. Detailed
compiler and test output goes to `release/build.log` under `--output`, or
`<work>/build.log` otherwise. `--verbose` also streams redacted output. A failed
build retains `failed-build.log`. Credentials are removed from child build
environments; known credential values are redacted. Git/API credential responses
are not logged. This is not a comprehensive secret audit of repository history.

`check` compares ready binaries, package payloads, installers, notices, signing,
records and every sidecar. `prepare` writes `release/manifest.json`, containing
notes, destinations, package hashes and sizes, signing policy, runtime-check
status and the proposed annotated tag object. It does not create or push a tag.
Review that file and test each native client/installer. Any release-input change,
including documentation, makes the build stale and requires a new candidate.

Known obsolete source/website bundles, aggregate sums and old readmes from the
previous release inventory are preserved under `<work>/superseded/` when
preparing new bytes. Unknown files cause refusal. Publication receipts are never
discarded or overwritten by rebuilding.

## Source pushes and publication

Push reviewed, committed source separately when needed:

```sh
python3 scripts/release.py source --to gitlab,github --dry-run
python3 scripts/release.py source --to gitlab,github --confirm-push
```

This preflights both branch pushes and never uses force, mirror or follow-tags.
`source_branch` chooses the destination branch; an empty setting uses the current
branch. `source --init --dry-run` is only for an extracted source directory and
verified empty remotes: it can initialize Git and create the first local commit,
but never uploads. It does not replace existing repository history.

Once the complete candidate, native tests, notes and destinations are reviewed:

```sh
python3 scripts/release.py publish --output outputs/release-0.1-test \
  --tag 0.1 --notes docs/RELEASE-NOTES.md \
  --to gitlab,github --confirm-publish
```

Choose `--to github` for GitHub only, or include `aminet` for a prepared Aminet
submission. `release` combines prepare and publish for an already verified build;
it does not build. Both publication commands require `--confirm-publish`.

All selected credentials, repositories, remote tags and existing assets are
preflighted before remote mutations. An immutable upload copy is retained under
`<work>/publication/files/`, with its manifest alongside. Those copies are checked
before every destination. The same prepared annotated tag object is pushed to
both repositories. Existing identical assets can be reused; conflicting notes,
unknown digests, sizes, links or package bytes stop publication.

GitHub uploads to a draft, checks returned SHA-256 digests and sizes, then makes
the complete release normal/public/latest. GitLab downloads and hashes generic
packages before publishing links, then verifies its latest release. Credentialed
API writes reject redirects; package-download redirects never forward API tokens.

Credentials are resolved only for selected publication destinations, from an
environment variable or a signed-in 1Password CLI:

```json
"credentials": {
  "github": {"provider": "env", "variable": "GITHUB_TOKEN"},
  "gitlab": {
    "provider": "1password",
    "vault": "YourVault",
    "item": "YourGitLab",
    "field": "openfp-release"
  }
}
```

A 1Password `reference: "op://Vault/Item/Field"` can replace vault/item/field;
`account` is optional. Missing or ambiguous lookups stop without printing secrets.
Builds and source pushes do not fetch API credentials. Git pushes use normal SSH
keys or Git credential helpers separately.

GitHub needs Contents write access. App installation tokens are supported:
preflight verifies the repository ID, name and URL against the installation's
repository list rather than requiring a personal user's push-role flag. GitLab
needs an active personal/project token with `api` scope and Developer access or
higher. Protected tags can require additional permissions.

## Aminet

Follow the current [uploading instructions](https://wiki.aminet.net/Uploading_instructions)
and linked [readme specification](https://wiki.aminet.net/The_Readme_file) for
**every** Aminet release. Last reviewed: 2026-11-28. The automatic checks below
cover file/metadata integrity; the content and licensing review remains part of
preparing the release.

Aminet receives exactly **`OpenFP.lha`** and **`OpenFP.readme`**, with that case and
no version in either filename. The LHA is an unchanged copy of the verified
versioned Amiga runtime archive. It is not rebuilt for Aminet.
These stable names are within the 30-character filename limit and use permitted
characters. Aminet permits mixed case; preserve the existing spelling for updates
rather than creating another entry. Local versioned packages and checksum files
are not submitted to Aminet.

Supply the public contact when preparing:

```sh
python3 scripts/release.py prepare --output outputs/release-0.1-test \
  --tag 0.1 --uploader release@example.org
```

Alternatively set `aminet.uploader` in the external configuration. It is public
metadata, not a password. Review it before submitting; leaving it empty is valid
for repository-only releases. `aminet.author` sets the public author credit.

The first line is `Short:`, with **at most 40 characters** in the description,
excluding its label/alignment. Use `Overhead tank combat and rescue missions`.
Do not repeat the product/filename, version or platform, wrap the description,
boast, or use excessive capitals. Mention a required non-English language if one
is ever introduced. `Kurz:`, when present, has the same length limit.

The local packager and submission preflight check metadata before FTP. For a
manually prepared submission readme, run:

```sh
python3 scripts/release_policy.py /path/to/OpenFP.readme
```

Local packaging without an uploader uses `--local-package`; this only checks the
local sidecar and does **not** make it eligible for Aminet submission. Submission
always requires a readable uploader email, the matching version and the stable
archive/readme pair.

The generated ASCII readme uses lines of at most 76 columns, and these ordered
headers: Short, Author, Uploader, Type, Version, Architecture, Requires,
Distribution, URL, then optional Replaces. The Aminet limit of 78 columns is
enforced, with LF endings and a blank line between metadata and body. Type is
`game/actio`, architecture is
`m68k-amigaos >= 3.0.0`. Its body contains FEATURES, INSTALLATION, SOURCE AND
LICENCE, and the full matching VERSION CHANGELOG in plain text. Requirements
cover ECS, 68040/68060, Chip/Fast RAM, TCP/IP for online play and AmiSSL 4.10+ from
the 4.x series for HTTPS. These files stay separately under `<work>/aminet/` and
are never GitHub/GitLab assets.

Normal same-name updates need no `Replaces:` field. If an older package used a
different name, put its exact Aminet archive path(s) in `aminet.replaces` in the
external release configuration, for example `['game/actio/OpenFP-old.lha']`
(use JSON double quotes in the actual configuration). The generated `Replaces:`
field and retained manifest must agree. Only name obsolete OpenFP entries that
this upload replaces; the tools deliberately reject wildcards. An empty list is
the default.

Before a new submission, preflight checks the current public readme and any
named replacements over HTTPS. An existing entry must have a different version;
its full matching changelog is included in the new readme. The tool follows
Aminet's recommended weekly update cadence and refuses updates less than seven
days apart. A missing entry (HTTP 404) permits a first submission; other lookup
failures or missing version/date metadata stop the attempt for inspection. An
already acknowledged submission is not uploaded again.

The packager and upload preflight test the LHA's file CRCs with Unix LhA (`lha t`),
in addition to the existing portable-header, payload and checksum checks. Set
`LHA` to a Unix LhA implementation if it is not on PATH. Upload preflight restricts
archive contents to the two game clients, custom installer/icons, maps, music,
documentation and licence/credit files; unexpected payloads require review.

Complete this content review during release preparation, before the existing
`--confirm-publish` step:

- Confirm redistribution rights for every asset, including music/remixes,
  samples, pictures and likenesses; keep author, licence and source credits.
  Exclude proprietary commercial/AmigaOS/Workbench files and unlicensed media.
  The Beam68-derived icons are project artwork under MIT, not Workbench files.
- If GNU/copyleft software is ever bundled, meet its source or written-offer
  obligations. Running GNU tools to build the game does not bundle those tools.
- Exclude prohibited sexual, insulting or obscene material and DMS disk images.
  OpenFP uploads a tested LHA, not disk images or unsupported formats.
- Describe any future demo/shareware/restricted functionality honestly in the
  readme. OpenFP currently ships the complete game with MIT code and separately
  credited asset licences. Preserve all applicable notices; `Distribution:` may
  only be `Aminet` or `NoCD`.
- Check existing Aminet entries for obsolete names, review any replacements,
  and ensure the metadata describes the actual requirements and changes.

Submission uses anonymous, unencrypted FTP to `main.aminet.net`, `/new`. Existing
incoming names cause refusal. A receipt is written **before** connecting for the
upload, and the readme is transferred last. Successful acknowledgement means
**`submitted_awaiting_moderation`**, not a published Aminet release. Potentially
partial uploads are never retried automatically; inspect the incoming server and
resolve recovery with Aminet while preserving the original receipt.

### Submit an already published candidate later

If a verified GitHub or GitLab receipt exists, use its retained package bytes and
changelog from the tagged commit. Working-tree edits do not force a rebuild of
that already published archive:

```sh
python3 scripts/release.py prepare-aminet --output outputs/release-0.1-test \
  --tag 0.1 --uploader release@example.org
python3 scripts/release.py publish --output outputs/release-0.1-test \
  --tag 0.1 --to aminet --confirm-publish
```

This writes a separate manifest, stable files and receipts under
`<work>/aminet-existing/`. It leaves the original publication manifest, assets,
tags and repository receipts untouched, and retains partial-upload protection.
The original exact annotated tag must still be available locally.

## Receipts and recovery

`<work>/receipt.json` binds the manifest hash to the current and completed
publication destinations. `<work>/aminet-receipt.json` tracks FTP acknowledgements.
With `--output`, `<work>` means the output's `release/` subdirectory.

After interruption, inspect logs, remote state and receipts before resuming the
**same** candidate. Do not delete receipts, edit fingerprints or disable checks.
Builds refuse any work directory with publication/submission receipts. For changed
inputs, use a fresh candidate output directory. There is no automatic network
retry or transaction spanning the services.

Prefer a new patch release for corrections to published packages. A notes-only
correction is a separate reviewed operation. Replacing published package bytes
requires an explicitly authorized recovery outside this normal workflow, retaining
the originals, hashes and replacement records on all destinations. Aminet may
require another submission. An older versioned Aminet entry is not automatically
removed when introducing stable filenames.

## Testing

```sh
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover \
  -s tests -p 'test_release*.py' -b
```

Tests use temporary repositories, local artifacts and fake HTTPS/FTP services.
They do not publish. Exercise adapters against dedicated test repositories before
production use, and complete native installer/controller/runtime checks separately.
Fingerprints prove matching inputs and bytes, not reproducible toolchains or
universal native compatibility. A remote change after preflight can stop a later
destination without undoing an earlier publication.

API references: [GitHub releases](https://docs.github.com/en/rest/releases/releases),
[GitHub installation repositories](https://docs.github.com/en/rest/apps/installations),
[GitLab releases](https://docs.gitlab.com/api/releases/),
[GitLab generic packages](https://docs.gitlab.com/user/packages/generic_packages/).

## Browser runtime and artwork gate

Keep the shipped web runtime with the game release. Rebuild it using a WASI
compiler/sysroot and a Python environment with Pillow:

```sh
CC=/path/to/wasi-sdk/bin/clang \
WASI_SYSROOT=/path/to/wasi-sdk/share/wasi-sysroot \
PYTHON=/path/to/python sh tools/build_web.sh
python3 tools/web_release.py check --native /path/to/ofp_match
```

The build stages world/Rhino artwork and `assets/runtime.json`, which binds core
source, native sprite inputs, Wasm and playback JavaScript hashes. Release
preparation checks this inventory, the current API/schema reference and the
recorded browser replay checksums. Node.js is required for release verification.
CMake's `web_release_parity` additionally generates native recordings for all
current worlds, including Rhino, and verifies them in both engines. Source or
artifact changes require rebuilding/restaging; these checks do not claim
reproducible compiler output or physical-device compatibility.

## Website readiness after migration

Deploy schema 27 with the updated website, then run `php inc/doctor.php` as the
web service user before starting updated public daemons. Its nonzero status
blocks readiness when schema, assets, writable storage or the installed map
validator do not match. `--smtp` optionally checks the mail connection and TLS
without sending a message. Update `ofp_match` and the browser inventory from the
same source; the tool's `--web-signature` includes shared core/rules and native
map-validation source hashes. Keep target hardware checks explicitly pending
until they have actually run.
