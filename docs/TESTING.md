# Testing OpenFirePower

`ctest --test-dir build` runs everything quick: the core, the network (also with the
clock at 25 days of uptime and just before it wraps), fuzzing (packets, and `fuzz_files`: every real map and replay, damaged the way files go wrong), the music, a virtual
game pad, the training, and `same_game_*`: replays recorded by a GCC build on Linux that
every build has to play back to the same checksums.

## Network documentation and inactivity

```sh
ctest --test-dir build -R '^(network_docs|afk|afk_clock_wrap|lobby)$' --output-on-failure
```

`network_docs` executes the marked private-server and replay examples in
[NETWORK.md](NETWORK.md) in an isolated temporary directory, checks the live
protocol/version output, and shuts down its loopback server. It needs no cloud
account or external services. `afk` uses real UDP clients to check private
warnings, host handover, manual/automatic starts, keepalives versus user actions,
match return/rejoin, stale assignment handling and loading/catch-up/spectator
exemptions. `afk_clock_wrap` repeats that suite with the millisecond clock set
just before wrap. These checks require local socket permission.

## Interface feedback

`presentation` checks objective transitions, notification expiry, silence after
replay seeks/catch-up, unchanged game state and connection progress. `stick`
checks keyboard/pad hint switching, drift rejection and graphics preference
persistence; `tvos_input` also checks Xbox/PlayStation labels. `amiga_settings`
checks the new graphics settings survive saves and default off in older files.

Manually check the Amiga cloud helper with networking unavailable, then restored:
pending changes must remain after restarting, sync from the menus and never
stall a match. Check both sides' radar markers and capture bars with effects
Off, High Contrast and Reduced Flashes. Test disconnected controllers and
Back/Cancel during map download, catch-up and server interruption.

## Reconnect, browser, replay and fairness checks

```sh
ctest --test-dir build -R '^(retry|browser_async|gallery_async|replay_meta|replay_events|map_fairness|editor|direct)$' --output-on-failure
```

`retry` runs a password-protected loopback match, reconnects with the same
identity/assignment and verifies catch-up checksums. It also rejects retrying
a permanent admission failure. `browser_async` gates a slow request and checks
responsive cancellation, discarded late results, queued refresh, failure/retry,
preserved favourites, filter/sort index mapping, empty results and viewport restoration.
`gallery_async` checks slow HTTP, drawing without network requests, instant
cancellation, discarded late downloads, invalid maps, completed saves and retry.
`replay_meta` checks new summaries and older recordings, unchanged recorded
inputs and checksum verification, metadata round trips, protected favourites
and names, safe copies of the last match, and fixed TLS diagnostics. `replay_events` verifies event
transitions, previous/next lookup, bounded scans and checksum failure handling.
`map_fairness` exercises the real engine, saved replays, snapshot hashes, unsafe
path rejection and safe embedding of report data.

Run the disposable MariaDB account tests described in [ACCOUNTS.md](ACCOUNTS.md)
for device metadata, owner-scoped revocation, browser CSRF and sign-out
everywhere. These tests never use the deployed website.

On real Amiga hardware, interrupt networking during a password-protected match,
restore it within 90 seconds, and check identity, score and checksum continuity.
Try cancelling, a completed match and an explicit kick. Check replay indexing,
skipping, partial markers, event jumps and responsiveness on a 68040. On desktop
and Apple TV, check slow/unavailable listings, repeated Refresh, Back and
controller event navigation. Inspect the account device table on narrow screens
and the [fairness report](FAIRNESS.md) with and without replay samples.

## The rules fingerprint

Every build measures what its game computes: at start it plays a few short fixed matches
(computer players, a storm, pickups and the hill, versus, a map file) and their checksums
make the rules fingerprint. `openfirepower --version` and `ofp_server --version` show it.
A game sends it when it joins; a server with another one refuses it with "this server's
game plays by different rules": the two would get out of step. It changes when the rules
change, or when a compiler or a platform computes something differently (as GCC and
clang once did); not for a comment or for building on another machine.

## When someone gets out of step

The server notices (every second it compares each player's checksum with its own), plays
that player's match again from the start, and the first time in a match writes:

- `desync-DATE-NAME-tickT.ofprep`: the match's replay, beside the server's log
- `desync-DATE-NAME-tickT-server.txt`: its state at that tick, as text

and the player's game writes, in its settings folder:

- `desync-DATE-tickT-game.txt`: the state there by its own rules (the match played again)
- `desync-DATE-tickT-game-live.txt`: the state as it really was in that run

Then `ofp_match diff SERVER.txt GAME.txt` shows the first lines that differ, which name
the thing that went apart (a tank's position, a shot, a row of the map, a computer
player's mind). The `-game.txt` differing means that machine computes another game
(rules, compiler, platform); only `-game-live.txt` differing means a one-off in that run.
By hand, on any machine: `ofp_match dump REPLAY TICK OUT` (or `openfirepower --dump
REPLAY TICK OUT`, on Windows too) and `ofp_match diff A B`.

## The soak test

On a server, for hours: `tools/soak.sh` starts `ofp_server` and a few `ofp_bot`
(headless players that play like the game does, in lockstep, with checksums), and
every minute writes the server's memory, CPU and open files to `samples.csv`. At the end,
`report.txt`: matches played, anyone out of step, errors, a crash, memory and open files
from the first hour to the end; exit status 0 only if all is well.

```sh
cmake --build build-server -j"$(nproc)"          # ofp_server and ofp_bot
tmux new -s soak 'tools/soak.sh --hours 24 --bots 6 --extras --near-wrap'
```

`--near-wrap` starts the clock 30 minutes before it wraps (day 49.7 of uptime), so the
soak goes through it; `--listing URL` announces on a listing too; `--help` lists the rest.

## Manual checks

Automatic repository jobs are disabled for now. Run the build and release tests
manually using [BUILDING.md](BUILDING.md) and [RELEASING.md](RELEASING.md).
To compare rules across platforms, save each build's `ofp_server --version`
output as `rules-NAME.txt`, then run `sh tools/compare_rules.sh rules-*.txt`.

## The balance test

Is one side favoured, by the maps, the rules or the computer players? `ofp_match balance`
plays equal sides (the same tanks, every one the computer's, at one level, side against side as
the team screen and the server play: no extra enemy tank from the computer) on the maps you give
it and on random battlefields, and counts each side's wins:

```sh
# capture the flag on every bundled map made for it, 4 seeds each, and 40 random battlefields
./build/ofp_match balance --goal flag --seeds 4 --random 40 --jobs "$(nproc)" --csv balance-flag.csv data/maps/*.ofpmap data/maps/original/*.ofpmap
# the other modes
./build/ofp_match balance --goal conquest --seeds 4 --random 20 data/maps/*.ofpmap
./build/ofp_match balance --goal hill --random 30
```

Options: `--goal` (flag, conquest, hill, annihilation, deathmatch, warlord), `--level`
(easy, normal, hard), `--side N` (tanks a side, 4; fewer if a map hasn't room), `--seeds N`
(matches a map), `--random N`, `--world NAME` (random battlefields in one world; else every
world in turn), `--minutes M` (a match's limit, 20), `--jobs N` (N matches at a time, each in a
process of its own: use the machine's cores; the results are the same), `--csv FILE` (a line a match). A map
whose `modes=` leaves the mode out is skipped. The last line says whether the difference is
more than chance gives (more than about twice the square root of the decided matches).
A match takes a few seconds on one core; a hundred, ten minutes or so, divided by `--jobs`.


## Bot strategy tournament

### Direct candidate-versus-baseline competition

Build and keep a baseline **after updating to the policy-capable tools**, before
changing the AI. Both binaries need `evaluate --policy-team`; older tournament
binaries do not implement that protocol. The candidates must simulate identical
rules: AI-only differences are expected, physics/rule differences are rejected
by periodic and final checksums.

```sh
cmake -S . -B build-ai -DOFP_BUILD_SDL2=OFF
cmake --build build-ai --target ofp_match --parallel
cp build-ai/ofp_match /tmp/ofp_match-baseline
# Make the candidate AI changes, then rebuild build-ai/ofp_match.
python3 tools/ai_tournament.py --engine build-ai/ofp_match \
  --opponent-engine /tmp/ofp_match-baseline --hours 6 --jobs 4 \
  --out /tmp/openfp-direct-comparison
```

`--matches N` counts **side-swapped pairs** in this mode: 20 pairs mean 40 games.
The first game puts the candidate at Camp; the second uses the same map bytes,
seed, mode, preset, difficulty, team-size limit and simulated time limit with
its side swapped. Each binary runs its own AI memory/random stream, receives
both sides' official commands and advances the usual tank update order.
The runner rejects mismatched physics instead of comparing unrelated games.

The run snapshots both binaries and all maps with SHA-256 hashes. `results.jsonl`
records every pair, commands, per-side diagnostics and any saved replays.
`matches.csv` includes pair status; `comparison.json` and `report.md` score only
complete pairs. A draw is half a point, a win one. Natural finishes remain
separate from time-limit results. Reports include 95% bootstrap intervals using
4,000 fixed-seed resamples of whole map/seed clusters; this retains both sides
and repeated modes/difficulties/presets together. At least two such clusters are
needed for an interval. A narrow interval on a limited map sample does not
establish general strength against players.

Progress reports update every 30 seconds; the final report computes uncertainty
intervals. Each game has the `--timeout` wall-clock limit. Cancellation and the
six-hour budget stop policy workers and retain completed results; unfinished
pairs are excluded. No public server, player account or network game is started.

```sh
OFP_MATCH="$PWD/build-ai/ofp_match" python3 tests/test_ai_duel.py
ctest --test-dir build -R '^(briefing|gallery_async|website_maps)$' --output-on-failure
```

### Historical self-play comparisons

Repeat a completed run after a gameplay change with its exact saved maps and seeds:

```sh
python3 tools/ai_tournament.py --engine build-ai/ofp_match \
  --baseline /path/to/previous-results --matches 1236 --jobs 4
```

`--baseline` reuses completed scenarios in match order, including their team-size
and match-time limits. `--matches` selects a smaller paired sample; omit it to
repeat every completed scenario. Map hashes are checked before running.
`comparison.md` and `comparison.json` compare objective points, flag pickups,
natural finishes, rescues, captures, early deaths, stalls, base time, attack time and low-progress time. Older results without the new metrics show them as unavailable rather than zero. Compare the same
sample before drawing conclusions; self-play statistics do not prove strength
against human players.


For a short regression check, first complete a baseline of at least 20 matches,
then repeat all of its scenarios with the candidate engine:

```sh
python3 tools/ai_tournament.py --engine build-ai/ofp_match --matches 24 \
  --minutes 6 --jobs 4 --out /tmp/openfp-ai-baseline
# Build the candidate, then compare the same saved scenarios:
python3 tools/ai_tournament.py --engine build-ai/ofp_match \
  --baseline /tmp/openfp-ai-baseline --jobs 4 --check-regression \
  --out /tmp/openfp-ai-candidate
```

The check fails if fewer than 20 pairs finish, any baseline scenario is missing,
or natural finishes, captures or rescues fall (or early deaths / low-progress
time rise) by more than the tolerance. The default tolerance is 10 percent,
with an allowance of one count or second for small samples; change it with
`--regression-percent`. `regression.json` records the pass/fail reasons. This is
a repeatable warning check, not statistical proof of stronger bots.

Reports list the worst objective/recovery cases with reproduction commands.
An early death is within ten seconds of spawning. A stall is five consecutive
one-second samples of travel intent with less than two pixels of movement on
either axis; the longest such run is recorded. Combat and deliberate defence
can explain these signals, so inspect their saved replay before changing AI.

`tools/ai_tournament.py` plays private, accelerated bot-versus-bot matches and
saves statistics for strategy work. It does not connect to a public server,
change the bots or train them automatically. Python 3.9+ is required.

Build the headless match tool on Linux or macOS:

```sh
cmake -S . -B build-ai -DCMAKE_BUILD_TYPE=Release -DOFP_BUILD_SDL2=OFF -DOFP_BUILD_TESTS=OFF
cmake --build build-ai --target ofp_match --parallel
```

Start with a short check, then run for up to eight hours:

```sh
python3 tools/ai_tournament.py --engine build-ai/ofp_match --matches 12 --minutes 6
python3 tools/ai_tournament.py --engine build-ai/ofp_match --hours 8 --jobs 2
```

On this development Mac, the existing evaluation build can be used directly:

```sh
caffeinate -i python3 tools/ai_tournament.py \
  --engine $HOME/Development/builds/OpenFirePower/AI/Tools/ofp_match \
  --hours 8 --jobs 2
```

By default, results go into a new dated directory under
`~/Development/builds/OpenFirePower/AI/`. Use `--out PATH` to choose another
new directory. Leave the command running, or use a terminal session manager
such as `tmux` on Linux. Ctrl-C stops the run and keeps completed results.

The runner covers the currently supported bundled maps and their allowed
modes, normal and hard bots, and two bot presets: `server` matches the dedicated
server's level-only setup; `local` uses the opening raider/siege roles of an
all-bot local Capture the Flag game. Classic retains the original classes and
does not gain the enhanced raider/siege preset. Team sizes are clamped to the
map's capacity, with at most eight tanks total. Each new round uses a fixed seed.

Use repeatable `--map FILE` arguments to narrow the run, `--levels normal`,
`--profiles server`, `--side 1` for two tanks, or `--minutes 20` for the simulated
match limit. The match limit can never exceed 30 minutes. `--timeout` limits
wall time per match; `--replays N` controls how many initial matches are saved.
Matches run faster than real time; `--hours` is a wall-clock budget.

The output directory contains:

- `report.md`: finishes, time limits, base/attack/repair time, flag pickups and
  matches with little movement to inspect.
- `matches.csv`: one row per team per match, suitable for a spreadsheet.
- `results.jsonl`: full per-match statistics and exact reproduction commands.
- `manifest.json`, `engine/` and `maps/`: a snapshot of the executable and maps,
  their hashes, source revision and run settings.
- `replays/`: the first N recorded matches, with resolved authoritative bot inputs.

Attack time measures AI intent, not every moment spent fighting. Low progress
is a routing investigation aid: turning or combat may also explain it. Base
time can be legitimate defence or repair. These measures overlap. Time-limit
points wins are reported separately from finishes before the limit. A self-play
win rate alone cannot show that a strategy improved; compare the same maps,
seeds, team sizes, presets and match lengths before and after a change.

For a single reproducible run and its playback check:

```sh
build-ai/ofp_match evaluate --map data/maps/ctf-duel-at-dawn.ofpmap \
  --profile server --level normal --side 1 --seed 7919 --minutes 20 --out bots.ofprep
build-ai/ofp_match verify bots.ofprep
OFP_MATCH="$PWD/build-ai/ofp_match" python3 tests/test_ai_tournament.py
```

The integration checks cover deterministic statistics, Classic restrictions,
replay checksums, input bounds, parallel reporting, timeouts and budget shutdown.

## The same on every compiler

The game's rules must give the same result whatever compiles them: gcc (Linux, Windows), clang (macOS,
the website's WebAssembly), vbcc and gcc for the Amiga. C leaves some things to the compiler, such as the
order in which a call's arguments are worked out, so two random draws as two arguments of one call land
differently under gcc and clang (that was the arenas' supply drop, until protocol 30). Draws go one to a
statement. To check, play the replay fixtures (two of them arena matches) with a clang build:

```sh
cmake -S . -B /tmp/openfp-clang -DCMAKE_C_COMPILER=clang -DOFP_BUILD_SDL2=OFF
cmake --build /tmp/openfp-clang --target ofp_match
for f in tests/replays/*.ofprep; do /tmp/openfp-clang/ofp_match verify "$f"; done
```

Run the CTest `same_game_*` fixtures after native builds. Check the WebAssembly
core with `node tools/replays_wasm.js tests/replays/*.ofprep` after building it
with `sh tools/build_web.sh`. Run the native replay checks below to validate an
Amiga build. A new mode or rule worth guarding gets a fixture:
`ofp_match bots --seed N --extras X --out tests/replays/NAME.ofprep`.

## Windows test kit

Use the portable ZIP's `windows-qa.ps1` and `WINDOWS-TESTS.md`. The script runs
engine, training and virtual-controller tests, checks their completion messages,
and writes separate logs plus `results.json` on the Desktop. It uses isolated
test profiles. The manual checklist covers MSI install/uninstall, display scaling,
fullscreen, physical controllers, explicit chat focus and mixed-client reconnects.
A successful cross-build does not complete this real Windows testing.

## Recovery, controllers and enhanced orders

`ctest -R '^(polish|editor|direct|stick|pad)$' --output-on-failure` covers checked,
rotating recovery generations (including a damaged newest draft), unfinished-map
restoration, controller calibration and menu navigation. Normal map loading and
playability checks still reject incomplete maps. Draft recovery accepts unfinished
work without bypassing parser bounds or structural checks.

For a manual recovery check, edit a disposable unfinished map, wait 30 seconds,
end the process, and relaunch. Restore should preserve its placed objects and
leave it unsaved. Discard should clear the recovery offer. A manually saved map
must remain untouched. In the Amiga Shell, `OpenFirePowerOnline
--editor-recovery-test` exercises four draft generations, corrupt-latest fallback
and unfinished-map loading using its own temporary test files.

The `polish` test also checks automatic-effects hysteresis, leader transfer,
order cancellation, forged/non-leader and stale-match requests, and identical
replay checksums for resolved server bot inputs. **Classic worlds, Classic rules
and free-for-all games reject team orders.** On every client, confirm the pause
menu hides them in Classic and offers them only to a human leader in an enhanced
team game. Network orders need the updated server; older protocol-38 servers do
not advertise this optional feature.

Use upstream SDL2 2.32.10, the framework used by the release packaging, for the
controller suite. If a system SDL compatibility package fails synthetic input
tests, repeat with the release framework before attributing it to the game.

Physical Amiga and Apple TV tests, and the Windows checklist, remain on
the release validation checklist in `docs/TODO.md`. Keep detailed local run
logs outside the source release.

## Amiga performance and reconnect checks

In the Amiga Shell, from the game drawer:

```
OpenFirePowerOnline --benchmark-detailed
OpenFirePowerOnline --stability-test PRIVATE-SERVER PORT 20
```

`benchmark.txt` compares library, blitter and CPU copies in solo, split-screen
and snow/combat scenes. It reports average and worst frame time, an approximate
95th percentile, simulation, terrain, objects, HUD, display wait and copy timings.
The histogram uses millisecond buckets. Use the same scene, CPU, memory and
display configuration before comparing results.

The stability run now uses the shared desktop/Amiga endurance runner: team changes,
chat, ready, map loading, disconnect/rejoin, official tick checks, match completion
and return to the lobby. It writes `stability.csv`, including free Chip/Fast RAM.
Run the clients together on an isolated private server and compare their world,
map and checksum reports using [ENDURANCE.md](ENDURANCE.md). A single transient
allocation is not evidence of a leak.

Local AI tests verify bounded route work and that recorded resolved inputs replay
with identical checksums. The virtual-controller test covers rename/chat keyboards,
profile focus, match reports, replay/awards buttons, editor menus and unplug/reconnect.

## Linux and Apple TV

Use openSUSE Leap 16 as the preferred Linux build and test platform for both
ARM64 and x86_64 packages. Test the desktop client and dedicated server on their
matching target architecture. The portable client must launch from an unrelated
current directory. Include desktop display and controller checks on the target
hardware. Optional local DEB packages need separate Debian/Ubuntu runtime checks.

Apple TV simulator checks cover the engine and controller-driven menus, keyboard,
chat, replays and editor. Device output requires your signing team. A physical
Apple TV/controller test and cloud-backed saves are pending before public release.

## Installer upgrade and library checks

Run `python3 -m unittest discover -s tests -p 'test_amiga_installer.py'` for
the rendered asset inventory, preservation guards, update prompt ordering,
licence notices and balanced native script expressions. The release package
suite also compares the archive and staged Installer bytes and extracts all
members using Unix LHa and, when `OFP_OLHA` is set, OLHa. These checks do not
replace running the native Installer: install into a disposable drawer, change
a launcher icon and bundled map, add a custom map/profile/replay, then update
and check all those files remain. Cancel the update prompt and check nothing
changes. Do not use an active installation for that test.

In the replay library, name and star the last match, record another match,
and confirm the kept copy remains. Check keyboard, mouse and gamepad actions.
On Amiga, use the Name/Star rows or F3/F4. Try old replays without winner
summaries; they must say result not recorded instead of inventing a result.

## Responsive libraries and profile conflicts

`browser_async` now round-trips all server filters through an isolated settings
file. `replay_library_async` gates slow metadata and HTTP operations, cancels them
without waiting, discards stale work, applies search/map/mode/favourite filters,
and validates downloaded replay files before committing them.
`profile_conflicts` exercises use-cloud/keep-local choices, immutable account
identity, per-client steering, refreshed revision writes, repeated conflicts,
local edits during a fetch and cancelled sign-in results. `account_conflicts_js`
executes the website autosave script with form events and simulated conflict,
success and expired-session responses. The disposable account HTTP suite checks
the authenticated preference snapshot and absence of credentials in conflicts.

On Amiga, check sign-in and replay scanning with a slow or unavailable network
or disk: Back/Escape must remain responsive and a cancelled result must not
sign in or change the selected profile/menu. Retry after the helper finishes.
In replay filters, exercise Search, Favourites, Map, Mode and Reset using the
keyboard and joystick/CD32 pad. These native UI/helper checks still require an
Amiga; cross-compilation does not verify target runtime behaviour.

## Save, cancellation and overview regressions

`atomic_file` exercises aborted writes, failed flush/close, failed backup
replacement, permissions and complete-file replacement with a readable backup.
On Linux it also uses `/dev/full` to exercise disk-full writes. `http_cancel`
uses a local HTTP fixture to stop an active GET/POST within 500 ms, reject partial
or oversized bodies and retry successfully. `http_cancel_plain` exercises the
socket transport separately, including cancellation during a deliberately
stalled DNS lookup. No production account service is needed.

`replay_library_async` downloads version 1/2 fixtures with LF/CRLF, rejects a
malformed recording, searches a title beyond the first 128 entries and checks
page counts. `replay_meta` rebuilds stale/corrupt caches after a recording changes.
Browser, gallery and replay fixtures verify shutdown cancels a blocked transfer.

`overview_cache` compares rendered pixels, moving markers, terrain destruction,
brightness/biome/dimension changes and renderer recreation. It asserts that
unchanged terrain causes no texture uploads, and prints cached/forced-rebuild
software-renderer timings. These timings are not a target-device FPS estimate.

Before release, verify Amiga paging forwards/backwards through over 64 recordings
with tied timestamps, favourites and a search matching an older file. Exercise
filter paging with both a joystick and CD32 pad. Verify Windows cancellation while
DNS/connect/read are stalled and repeat the Apple TV gamepad checks on hardware.
Cross-builds do not replace these target runtime checks.

The 25-day uptime UDP fixture also checks chat flood limiting. Its initial
refill clock must be initialized before calculating elapsed time, preventing
a new connection from receiving extra refill credit based on system uptime.

## Cloud-owned dedicated servers

`server_ownership` checks private credential persistence, failed-pairing preservation,
HTTPS-only credential use, identity-based grants, active admin removal and private
admin-password compatibility. `server_owner_cli` checks public/private/code policy
and proves `--check` needs no remote service and prints no credential. `cloud_worker`
checks scoped verification, queue bounds, owner/admin refresh and disconnection.
The cloud admission test verifies automatic owner rights and still requires the
join password.

The disposable MariaDB/account HTTP fixtures cover schema 13/14 upgrades to 25,
owner-only delegation, CSRF, account-ID authorization, protected listing updates,
private code announcements, credential rotation/revocation and owner deletion.
`server_pairing` additionally checks migration grace for existing credentials,
ten-minute PINs, concurrent redemption by two PHP workers, per-IP/PIN attempt
limits, identity/admin preservation, expiry, revocation, transfers and privacy
cleanup. It skips without `OFP_ACCOUNT_TEST_DSN`; run it explicitly against an
isolated MariaDB fixture:

```sh
OFP_ACCOUNT_TEST_DSN='mysql:host=127.0.0.1;dbname=openfp_account_test' php tests/test_server_pairing.php
```

Use only the explicitly named `openfp_account_test` database. No production
account, SMTP relay or public dedicated server is contacted by these tests.

Before deployment, upgrade the website schema, create a setup PIN under My servers and run
`--pair` as the dedicated service user, join as owner/admin/ordinary player, remove an admin while connected,
and confirm they lose admin controls within 30 seconds. Disconnect the server
from its owner's account and confirm it stops. Repeat with a join password and
confirm even the owner cannot bypass it.

## Disposable Linux deployment test

Run this only in a fresh disposable Linux VM with systemd, as root. It refuses
existing OpenFP installations and existing `openfp_account_test` databases.
For Debian 12, install dependencies and start MariaDB:

```sh
apt-get update
apt-get install -y build-essential cmake libcurl4-openssl-dev libsqlite3-dev php-cli php-mysql mariadb-server openssl
systemctl start mariadb
OFP_DISPOSABLE_LINUX_TEST=1 python3 tests/linux_server_deployment.py
```

The fixture copies the source into temporary storage and uses the actual service
installer, `/usr/bin/ofp_server`, service user, service hardening and persistent
state directory. A temporary loopback TLS website and disposable accounts replace
the public account service **only inside that VM**: its hosts file and certificate
trust are restored in `finally`, and its test database is dropped. TLS verification
stays enabled. Production binaries retain their normal account-service URL.

Checks cover a missing-owner installation staying stopped, service-user owner
login and credential permissions, UDP-probed public listing, local-profile
rejection, cloud account admission, owner protection, live delegated admin
addition/removal, durable moderation history, expiring manual mutes, mutual cloud
friends, protected join/watch invitations, restart recovery, and private
local/cloud profiles with both correct and incorrect server passwords.

The service is stopped afterward; installed binaries/configuration remain inside
the disposable VM for inspection. Destroy that VM after reviewing the printed
log location. Never run this fixture on a production or shared Linux server.

Account unit/HTTP tests also cover wrong recipients/passwords, offer cancellation,
expiry, replayed acceptance, owner-only history/status, HTML escaping, idempotent
reports, and anonymization when accounts are deleted. Native ownership tests
exercise revoked admins attempting to act and owner protection before any ban
is persisted. Worker tests verify retrying an audit report reuses its event ID.

## Durable moderation and cloud social checks

`audit` exercises permissions, corrupt-record rejection, FIFO ordering and
reopening a queue after process exit. `moderation` checks strict duration syntax,
owner protection, expiry, mutes and removal; `moderation_db` checks legacy SQLite
upgrades, restart persistence, expiry, paged lists and offline name lookup beyond
64 restrictions. `admin_panel` verifies target identity, confirmation, paging and
revoked access. `social_panel` verifies controller actions, friend acceptance,
remove confirmation, invite expiry and preservation of password/watch fields.

The account unit/HTTP fixtures cover schema 23 migration, mutual acceptance,
recipient/session isolation, CSRF, invitation expiry and password markers,
duplicate restriction reports after removal, and JSON exports without keys,
passwords, sessions or server credentials. Profile replies include friend names
only when clients send `friends=1`, preserving older reply buffer limits.

Physical Apple TV, PlayStation/Xbox controller and AmigaOS UI checks remain
manual: open/close panels, cancel during slow requests, type names with the
on-screen keyboard, accept protected join/watch invitations, and cancel the
password prompt before an ordinary join. Check that no cancelled watch choice
leaks into the next connection.

## Moderation outcomes, social refresh and diagnostic privacy

`moderation_atomic` starts a fresh child process, commits a restriction/receipt,
then exits before finalizing the journal. Recovery must recognize the committed
change and distinguish an intent that never ran. An SQLite trigger simulates a
receipt failure and verifies that the restriction rolls back. This also checks
database error reporting. A fresh exec avoids inheriting Apple's initialized
system SQLite across fork. `diagnostics` checks the explicit export field list,
private permissions, numeric health values and failed writes.

`social_async` exercises opening during a background request, cancellation,
account switching, confirmation protection, controller/profile sign-out and
suppressed polling in gameplay. Set `OFP_SOCIAL_SCREENSHOT` to a temporary BMP
filename to render the blocked-player panel with the actual UI theme.
`social_refresh_js` checks unsent usernames/server choices, focus during a
transfer, hidden pages, overlapping requests and offline retry. `social_panel`
and `cloud` cover shared controls and reply validation. The PHP unit/HTTP suites
exercise schema 23 upgrades, mutual contact blocks, owner-only block lists,
protected refresh snapshots, badges and failed/completed moderation reports.

The disposable Linux fixture checks `/health`, private diagnostic output and
completed moderation uploads under systemd. Build Windows and AmigaOS clients
from the same source and build/run the tvOS simulator app. Simulator launch and
virtual-controller checks are automated evidence; physical PlayStation/Xbox,
Apple TV and Amiga checks remain separate. In the simulator, an emulated extended
controller may be present even without physical hardware.

The current hardware checks remain pending at the user's request. Overnight
mixed Windows/macOS/Amiga/Linux runs remain a separate release qualification;
short automated smoke runs do not substitute for them. Use `docs/ENDURANCE.md`
and retain the CSV report, exact builds and comparison. Never mark a required
platform complete using a headless peer's report.

## Server recovery regression checks

The native suite includes `match_outbox` (private durable files, restart/retry,
corruption), `match_delivery` (actual daemon serialization, outage and unknown-200
retry, explicit acknowledgement), `server_doctor` (mocked DNS/TLS/auth/listing
failures and no local writes), `maintenance` (countdown/start blocking while a
round is preserved) and `server_owner_cli` (offline checks, private doctor and
idle signal drain). `server_refresh` uses temporary binaries/units and a mocked
systemctl to check success, unsupported-version refusal, cancellation and rollback.
No real service is changed. `server_ownership` covers lost prepare/commit responses
and recovery of the saved credential without exposing a PIN.

The isolated MariaDB `server_pairing` test covers two-phase setup, hashes only,
expiry, idempotent commit without runtime rebinding, and cancelled recovery after
revocation/global sign-out. Account HTTP checks cover setup/resume/commit/doctor,
retry after runtime changes, match delivery deduplication and 409 conflicts.
Use `tests/test_accounts.php` separately for fresh/schema-13/schema-14 migrations,
account deletion and full-reset coverage. See [AI hill validation](AI-HILL-VALIDATION.md)
for the scoped bot experiment. Physical Apple TV/Amiga checks and a real Linux
systemd deployment remain separate checks; local mocks do not establish those.

## Browser, map revision and telemetry checks

`web_replay` checks real Wasm playback, cancelled/overlapping seeks, rewinding,
checksum failures, LF/CRLF handling, truncated input and event deduplication.
`web_viewer` checks that stopping a seek retains the loaded replay and that Play
resumes it. `web_release_parity` checks source/artifact inventory, public API references and
native/browser checksums for legacy fixtures and generated modern world/Rhino
recordings. `match_report` checks damage capping, accuracy and unchanged
simulation checksums. Server-status/diagnostic tests cover owner health fields.

With the explicitly disposable MariaDB fixture, run:

```sh
OFP_ACCOUNT_TEST_DSN='mysql:host=127.0.0.1;dbname=openfp_account_test' \
OFP_TEST_MATCH=/path/to/ofp_match php tests/test_map_community.php
```

The test validates immutable revisions, creator authorization, stale updates,
hidden maps, latest-version filtering and privacy/full reset. Set the same
`OFP_TEST_MATCH` when running `tests/test_account_http.py` to exercise publication
forms, CSRF, history/download pages, richer match reports and private health.
Physical Apple TV/Amiga checks remain separate from native/cross-compile checks.

## Retention, publishing and deployment diagnostics

`match_retention` uses the disposable `openfp_account_test` MariaDB fixture to
check interleaved server IDs, the 500-row server cap, age cleanup, persistent
career contributions, backfill and privacy/full reset. Set `OFP_ACCOUNT_TEST_DSN`
and `OFP_ACCOUNT_TEST_USER` as for the account tests. Updated account HTTP checks
exercise native map publishing, unchanged-upload retries, stale revisions and
career totals across duplicate delivery acknowledgements.

`map_publish` uses a delayed transport fixture to test background cancellation,
revision origins, conflict feedback and discarded results after an account
change. `gallery_async` covers legacy catalogue compatibility. `tvos_input` uses
virtual Xbox/PlayStation controllers to test reversed reconnection order,
replacement-slot claiming and held-button suppression. `profile_conflicts`
checks that missing devices retain their signed-in slots.

`ai_web_report` checks paired/self-play report calculations, exclusions, public
field filtering, sample export, immutable output and replay path traversal.
`web_doctor` checks real native/browser fingerprints, mismatch detection,
filesystem probe cleanup, output redaction and an SMTP fixture that accepts
EHLO/QUIT only. Without a database fixture it expects the database check to fail;
with the fixture it requires a passing schema check. Physical tests are separate.

### Editor libraries and navigation

`test_editor_library` checks persistent prefab round-trips, footprint rejection,
checksum/torn-file rejection, bounded immutable versions, safe copy filenames,
and recent-file deduplication/removal. `test_map_edit` checks filled shape masks
and the existing atomic placement/undo rules. `test_editor` drives the real SDL
menus through save, restart/reuse, version restore, copy identity isolation,
eyedropper and zoom/minimap workflows. `OFP_EDITOR_SHOTS` writes software-rendered
BMP previews for visual inspection, including the 50% and 200% canvases.
AmigaOS and Apple TV physical interaction checks remain pending.

Object-inspector checks in `test_map_edit` cover footprint/floor selection,
indestructible and destroyed structures, all stat rows, map-edge clearance,
owner/enemy gate permissions, and blocked garage exits. A combat fixture checks
reported rocket damage/salvo against the projectiles actually fired.
`test_editor` exercises mouse/controller entry and selection, ignored edit
shortcuts and paint/erase gestures, empty selection, minimap navigation and
50/100/200% overlays. Optional screenshots include `inspector-garage`,
`inspector-blocked-exit`, `inspector-200`, `inspector-50`, `inspector-rocket`
and `inspector-empty`. Physical AmigaOS/Apple TV checks remain pending.
