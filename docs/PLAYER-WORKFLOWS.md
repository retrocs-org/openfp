# Private maps, replay moments and recovery checks

Website upgrades require `php inc/migrate.php up` (schema 29). The gallery migration
indexes existing header metadata in bounded batches. Run migrations before deploying
clients that use private library actions. No production migration is run by the tests.

## Administration

Use HTTPS at `/admin/`. `site.admin_token` remains the shared admin credential.
Rotating it invalidates all existing admin sessions on their next request. The
separate `ofp_admin` session has a `/admin/` cookie with HttpOnly and SameSite=Strict,
a one-hour absolute lifetime and a 30-minute idle timeout by default. Override
`admin.session_seconds` and `admin.idle_seconds` in config.inc.php (60 seconds to
24 hours). Five attempts per IP per five minutes are allowed across PHP workers
and browser sessions. A database outage fails login closed.

Search and pagination include hidden maps and old revisions. Hide revision affects
one immutable map ID; Hide series affects every revision. Restoring a series leaves
individually hidden revisions hidden. Moderation and publishing lock the same series
record, so a concurrent upload cannot bypass a series hide.

## Private map library

The signed-in account page links to `/account/library/`. Upload an unfinished
`.ofpmap` as a private backup; download a copy or remove it later. Only the owner
can access raw draft text. No draft is announced, indexed publicly or published.
Limits are 20 drafts of 200 KB each and 64 favorites across all gallery services.
Deleting an account erases the library; account exports include its content.

Desktop and Apple TV clients automatically sync gallery favorites for the active
cloud account and retain an account/service-specific local cache with pending
changes. Retries use idempotent per-map deltas. Other accounts and local profiles
keep separate favorites. Network errors retain local pending changes and retry.
The editor's Network menu provides **Back up privately** and **Private cloud
library**, separately from **Publish / share map**. Save locally first. Restore
writes a new file; use File > Open to edit it. Remove requires a second press.
The gamepad controls are A to restore, X to remove, Y to refresh, Back to cancel.

Backups retain a `.private` sidecar with an opaque owner fingerprint, private draft
ID and expected revision. Keep it with your local map if you want to update that
backup. A stale update is rejected; restore the newer draft or back up a new local
copy. Interrupted requests can be retried with the same ID. A backup requested during
another library operation queues a snapshot of the saved map. Later edits do not
change that snapshot. Errors stay visible until resolved or cancelled; use Retry,
Restore cloud copy, or Save as a new draft. A restore always creates a separate
local file. Closing the panel or changing accounts cancels the pending snapshot.

The Amiga online client's editor also has Network > Back up privately and Private
cloud maps. These use an AmiSSL background worker. Select a draft with Up/Down;
Left/Right chooses Restore copy, Remove copy or Refresh. Fire selects and Mine
returns; removing a cloud copy requires a second Fire press. Restored maps appear
under `PROGDIR:maps/private-<id>-r<revision>-<copy>.ofpmap`; open one from File.
The signed-in account is checked again before accepting any worker result.

## Replay bookmarks

While watching a native SDL replay, press **M** or **R3** for bookmarks. Select
**Bookmark this moment**, enter a name, and keep at most 16 moments per replay.
Select an existing bookmark to seek; Delete/X removes it and N/Y renames it.
Bookmarks pause playback and use `.meta` sidecars; recordings and checksums stay
unchanged. Keep sidecars with replays when copying them. Saved replay copies keep
bookmarks, and auto-pruning retains bookmarked recordings. Version-1 metadata is
still accepted; the game now writes version 2.

The browser stores named bookmarks on the current device, keyed by a SHA-256 hash
of the replay text. Local replays are not uploaded. **Link to this moment** exposes
a URL with tick, follow and zoom for hosted match, daily or AI sample replays.
Opening it pauses at that moment after bounded seeking. Loading a local file on a
hosted page disables that link. Live streams do not create static time links.

On AmigaOS, F3, Mine or CD32 Play opens the paused bookmark menu. Choose Add at
current moment, or select a saved moment and choose Seek / Rename / Remove with
Left/Right. Names support keyboard typing and joystick character selection:
Left/Right moves the cursor, Up/Down changes the character, Fire saves, Mine
cancels. Choose Back to replay library to leave playback. Bookmarks on temporary
last/daily/hosted recordings first keep a separate replay copy. Seeking remains
bounded per frame; marks do not change recorded inputs or checksums.

## Resumable account erasure

Schema 29 adds a private cleanup queue. Account deletion immediately removes
credentials, sessions, drafts, preferences and social links. Historical names are
then anonymized in small transactions with a saved cursor. Team scores and match
results remain; stored names become Deleted player. Large replay input BLOBs stay
inside MariaDB; only a bounded header/map prefix is read and rewritten by PHP.

The deletion page continues its own job; account-service maintenance advances a
small amount of queued work too. Schedule this CLI worker to finish pending jobs
even on a quiet site, using the normal web-service database identity:

```sh
php inc/erase-accounts.php --limit 250 --seconds 2
php inc/erase-accounts.php --status
```

For example, run the worker once a minute with cron. A database or process failure
retains the last committed cursor; rerun the same command. Output reports only
pending job counts. The queue temporarily holds the old name/email needed to find
legacy records and removes them when complete. The old username is reserved while
cleanup runs. Include this private table in database access controls and the normal
backup retention policy. Full data reset clears it too. Administrative global
account deletion uses the same queue. Independent server logs and downloaded
replays still require removal by their holders.

## Reproducible network checks

`net_uptime_25d` and `net_clock_wrap` use a test-only manual clock. The same start
value and fixed map seeds work independently of the host's uptime. To record a
compact state trace from a development test binary:

```sh
OFP_NET_VIRTUAL_START=4294957296 OFP_NET_TRACE=/tmp/openfp-wrap.csv build-check/test_net
```

`test_net modes` and `test_net spectator` isolate mode starts and delayed endings.
End packets now include the assignment and final input tick, so a stalled spectator
can drain the final inputs before showing the result; legacy end packets remain
accepted. The regression deliberately pauses a spectator before the last tick.

## Controlled recovery endurance

Build with SDL and tests enabled, then run (Linux or macOS):

```sh
cmake -S . -B build-check -DOFP_BUILD_SDL2=ON -DOFP_BUILD_TESTS=ON
cmake --build build-check -j
python3 tools/recovery_endurance.py --engine build-check/test_recovery_endurance \
  --cycles 10000 --output /tmp/openfp-recovery-run
```

Use a new output directory each run. The fixture runs in one process, injects
service failures/cancellation, changes accounts during a backup, checks atomic
save failures and successful retries, and repeatedly detaches/reconnects a virtual
gamepad. It uses fixture credentials and synthetic transport, never a public
server or real account. `memory.csv`, `run.log` and `report.json` capture results.
The default RSS growth budget is 16 MiB after eight warm-up cycles; unsupported
RSS collection fails the report instead of claiming a memory pass. A short run
is a regression check, not a leak-free guarantee or a replacement for real network
and physical Apple TV, Amiga, Windows and Linux device tests.
