# Changelog

Detailed website and backend history is recorded separately in the
[public web changelog](public-website/CHANGELOG.md).

## 0.1 — First release

### Water and bridges

- Shallow water (`w` in map files), a new tile for every enhanced world but Moon Base: driveable at about 60% speed with half the acceleration, shots pass over it, no mines in it; the computer's tanks weigh it in their routes. On Volcanic it is a cooling lava crust that also wears off a point of armour every four seconds (never the last). Classic rules turn it to sand.
- Deep water sinks tanks with enhanced rules, on every map: once the middle of a tank is over it, the tank is lost with a splash and "YOUR TANK SANK!"; a carried flag goes home. Computer tanks keep out and route clear of it. Classic rules keep the original's wall. Replays recorded before this (no `water_rules=1` line) play back as recorded, deep water a wall.
- Bridges (`H`): decks over deep water. A tank's shots across a bridge break it (four hits a tile; heavy shells, rockets and mortars count double; map guns never do); a broken tile becomes a wrecked bridge (`h`, deep water) and sinks whatever stands on it. A tank waiting still at the end of the gap, by the bridge's posts, rebuilds it a tile every three seconds, unless the map says `bridges=fixed`. Maps can start with wrecked bridges. Classic rules make a bridge a causeway.
- Shores: shallow water joins deep water in the renderer without an edge, the shore drawn on its outer side, from each world's own water art (rippling, rounded corners; crust plates and a glow on Volcanic); bridges have plank decks (iron plate on Volcanic and Sci-Fi), rails, posts at each end and visible damage. The Amiga client draws shallow water as a dithered mix of its water and ground art, a bridge as road and a wrecked one as rubble; its radar, previews and the web replay viewer have colours for all three.
- Changes the rules fingerprint (a water and bridge scenario joins it): builds without them can't join servers with them. The browser core is rebuilt; two recorded water matches with bridges join the native/browser parity fixtures.

### Map editor: palette, path and smooth, prefab triggers, fairness, version diff, Amiga parity

- Command palette (/ or Ctrl+K): type part of any menu row or tool and Enter goes there. Menus now scroll past nine rows (Options has its Back row again).
- New tools: Shallow (Crust on Volcanic) and Shore (Ground); Bridge, Wrecked Bridge and Path (Roads), which lays a four-way-joined road from one point to another with bridges over deep water and fords kept; Smooth (Nature), which tidies natural terrain while held. Options > Bridges: rebuildable or not. Random Map's Water setting adds "+ Shores".
- Prefabs carry their scripted events: zones inside the copied area and the triggers acting only on places inside it, kept in the Prefab Library (a backward-compatible extension of the prefab file), turned with the clipboard and renumbered when pasted. Ordinary copy/paste/move never duplicates triggers.
- Fairness: the playtest panel and Validate Map show how much of each side's routes the other side's guns fire on, with a verdict when one side has it at least twice as bad, and the fords and bridges on them.
- Changes since a named version: Canvas View (or D in Named Versions) marks changed ground, added, removed and changed buildings, and counts zone, trigger and setting changes, live as you edit.
- AmigaOS editor parity: Test Run options, the Random Map page, Fill Area, Turret Coverage, Changes Since a Version, Options > Bridges, the water, bridge, Path and Smooth tools, the playtest's guns-on-routes line, prefab triggers and a Triggers page that edits zones and triggers as their map-file lines; scrolling menus. The shared test-run setup, Shore brush and trigger-line reader/writer moved into common code.
- Validate Map warns about shallow water or bridges a world turns to land, broken bridges that can't be rebuilt, and deep water near garage exits, flag bases and arena spawns.

### Map editor: triggers, fill, coverage, test runs, random maps and balance

- Scripted events: maps can carry up to 32 triggers and 16 zones (`zone=` and `trigger=` lines). Conditions: time, a side entering a zone, a building falling, men rescued, enemy tanks destroyed, or another trigger (optionally delayed); "repeat" fires again each time. Actions: side-specific messages, destroying a tile, building or whole zone, building structures (waiting for room), weather changes, a win or a draw. They run in the shared lockstep simulation, so network play, spectators, replays and the web viewer see the same events. A new Triggers panel in the desktop editor edits them, with zones drawn and map places picked on the map; Validate Map warns about triggers that can't work. Changes the rules fingerprint: builds without triggers can't join servers with them.
- Fill Area: the F key's flood fill moved into the shared editing code and now follows the brush's rules (symmetry, the world's ground, generated bases, buildings and spawn points), previews its area from the Draw Shapes menu and is one undo step. Previously it painted raw tiles and could spread through base ground.
- Turret coverage overlay (Canvas View): where each side's tanks can be hit, distinguishing a gun's firing lanes from tiles it sees but won't fire on, by the combat rules (checked against real turret fire in tests).
- Test & Validate menu: test from the start or the cursor, as camp or fortress, with chosen numbers of allied and enemy bots and their level, fitted to the map's garages or spawns. Validate Map moved here (F7 still works); the main menu gains Triggers.
- Random Map menu: a visible, rebuildable seed; water, forest, rocks, roads and buildings from 0% to 200%; 180-degree symmetric terrain with mirrored bases. Match battlefields are unchanged (the default settings reproduce the existing generator exactly).
- Bot playtest balance line: "even" or which side is favoured, judged against a 95% chance margin for the number of decided matches, plus the validation's route-length comparison.
- Fixed `fuzz_ui` expecting the protocol below the current one to be incompatible (protocol 40 is still supported).

### Security audit fixes

- Network protocol 41: the WELCOME now carries an 8-byte session token that ends every later client packet; the server drops packets without it, so a forged source address can no longer send a player's BYE, INPUT or CHAT. Protocol 40 games still connect (oldest supported stays 40), identified by address as before.
- Player keys and server secrets come from the system generator on every platform: BCryptGenRandom on Windows (previously a time-seeded generator with only 32 bits of state, whose keys could be brute-forced). AmigaOS, which has no system generator, now uses a SHA-256 pool of clocks, beam position and machine state; servers refuse to create secrets without a system generator.
- Plain-HTTP requests (builds without libcurl) no longer raise SIGPIPE when the peer closes mid-request.
- Fixed a read of uninitialised data in rating updates for computer players, `server_close()` skipping a socket on descriptor 0, and the owner CLI test failing (instead of skipping) on builds without TLS. Regenerated the browser runtime inventory (`net.h` changed; the WebAssembly core is unchanged).

### Map object inspector

- Added a read-only building inspector to the SDL and AmigaOS editors, with team, footprint, coordinates, durability and destruction points; turret damage, sustained RPM, range and burst/salvo sizes come from the combat table.
- Added zoom-aligned footprint/clearance markers and garage exit arrows. Exit checks use the tank collision box and team gate permissions; blocked exits are marked separately from advisory placement space.
- Inspector navigation, mouse gestures and edit shortcuts preserve the draft and undo history. Regenerated the browser runtime inventory after exposing the shared combat statistics.

### Editor libraries, map files and navigation

- Added persistent named prefab libraries with artwork previews and the existing atomic placement checks on SDL and AmigaOS.
- Added Save As / Separate Copy, recent maps and named local version previews. Restored versions become independent drafts; separate copies do not inherit gallery or private-cloud identities.
- Added 50/100/200% canvas zoom, a tile grid, clickable minimaps, filled rectangles/circles and terrain/building eyedroppers. Previews and undo remain aligned at each zoom.
- Local SDL map saves now use checked atomic replacement and keep the previous complete file as a backup.

### Visual editing, selection tools and map comparisons

- Tool palettes use world artwork; copied terrain/buildings appear as placement ghosts on SDL and AmigaOS.
- Added line, rectangle and circle previews with symmetry and a single undo step. Selection tools support cut, atomic overlapping moves, duplication, deletion and terrain replacement with whole-building protection.
- Resizing keeps authored positions and settings. Shrinking previews crop losses, removes clipped buildings whole and prevents losing generated bases or entire team areas. Undo restores the prior size.
- Bot diagnostics overlay deaths, early deaths and stationary episodes, hiding when a snapshot becomes obsolete. Completed tests of saved A/B versions can be retained, compared and exported with matching seeds, rosters and settings.

### Map editing and quick bot diagnostics

- Added bounded undo/redo on desktop, Apple TV and AmigaOS, with grouped terrain strokes and restoration of areas, details and options.
- Clipboard copy requires whole buildings; paste previews commit atomically with destination ownership, limits and world checks. Added rotations, mirrors, symmetry painting and CTF/Conquest/TDM starter layouts.
- Validation runs incrementally after edits, checks every garage/spawn and marks issue locations. Fairness metrics identify their source start.
- Added cancellable snapshot bot batches from the editor and `ofp_match playtest`, with paired rosters, side wins, early deaths, stationary episodes, objectives and standalone interactive reports.

### Recovery, Amiga workflows and repeatable builds

- Fixed end-of-match ordering for delayed spectators: assignment-scoped final ticks let clients consume the final inputs before ending. Network wrap tests use a deterministic manual clock and fixed seeds, with optional state traces.
- Private map backups now queue saved snapshots behind background sync. Persistent errors offer retry, cloud-copy restore and saving as a new draft.
- Added native Amiga private map backup/restore and joystick-accessible named replay bookmarks; temporary recordings are kept separately before bookmarking.
- Added one-command local client packaging with source snapshots, Linux VM/native wrappers, verified checksums, safe output replacement and rollback backups.

### Admin sessions, private maps and replay bookmarks

- Admin sessions expire, are invalidated by token rotation, require HTTPS and use database-backed login limits across browsers.
- Gallery filters use stored metadata. Administration searches and pages through all revisions, with independent revision and series visibility controls.
- Added a private cloud map library with bounded drafts, revision conflicts, retry-safe saves, export/deletion and service-scoped favorites. SDL clients (desktop and Apple TV) sync favorites automatically and offer editor backup/restore through Network. Restores create separate local copies.
- Added up to 16 named local replay bookmarks, controller navigation, browser bookmarks and links to hosted replay moments with a followed tank. Older replay metadata remains readable.
- Added a controlled-failure endurance runner covering outages, cancellation, account replacement, save failure, publication retry and virtual gamepad reconnects, with CSV memory samples and a JSON recovery report.

### Persistent statistics, map publishing and controller recovery

- Corrected per-server match retention and added schema-27 career totals that survive history/replay cleanup, with retained-history backfill, account export/deletion and full-reset support.
- Game galleries show creator/revision information and available updates. Cloud editor publishing supports immutable owned revisions, unchanged-request retries and stale-edit protection; downloaded versions remain separate. AmigaOS cloud publishing uses a separate HTTPS worker.
- Controller removal retains signed-in profiles and player assignments. Local play waits, online inputs stay neutral, reversed reconnections restore device slots and Start can claim a replacement; held inputs are suppressed until released.
- An offline AI report exporter and public dashboard compare map/mode/difficulty results, paired uncertainty, stalls and objective contributions with sanitized sample replays.
- A CLI website doctor checks schema, storage, browser assets, native validator compatibility and optional SMTP greeting/TLS without sending mail or exposing credentials.

### Website replay parity, contributions and community maps

- Browser replays use all world sprite sheets and Rhino artwork, verify recorded checksums, index event navigation separately and seek with bounded cancellable work. The profile sprite scale follows the expanded atlas.
- Weapon damage, shots and tank-hit accuracy join flag/checkpoint/control/rescue contributions in game reports and public match history. These report-only counters preserve simulation checksums and legacy replay behavior.
- Owner-only server health shows maintenance, match/moderation queue counts and ages, latest successful match upload and database errors, including clearly marked last-reported offline data.
- Creator-owned community maps have validated, immutable revision downloads, stable series, latest-version discovery and fairness details. Existing editor uploads remain supported.
- Release checks bind browser artwork/runtime/JavaScript to source hashes, exercise native and browser replay fixtures and check the public API reference.

### Server recovery, maintenance and diagnostics

- Public match results persist in a private disk outbox and retry with stable event IDs. Website acknowledgements remove them only after transactional deduplication; outages and daemon restarts no longer discard queued reports.
- Maintenance finishes the current match, blocks new rounds and exits normally. The systemd unit and refresh script use draining, safe cancellation and binary/unit rollback; unsupported older servers are left running for a manual first upgrade.
- `ofp_server --doctor` reports configuration, map, file access, DNS, HTTPS, credential and listing health without binding a runtime or writing local state. Reports omit credentials and private paths.
- PIN pairing saves a recoverable pending credential before committing its activation. Lost replies and interrupted setup resume with the same server ID; incomplete rotation leaves the working token usable.
- In games with recorded bot commands, hill defenders retain their objective while their team owns the hill; eliminated/respawning teammates no longer occupy defensive assignments. Legacy replay AI remains unchanged. See the measured [AI validation](docs/AI-HILL-VALIDATION.md).

### Dedicated-server PIN pairing

- Dedicated-server setup uses one-time website PINs and scoped 90-day credentials, with private local storage, expiry warnings and identity-preserving re-pairing. Public cloud admission and server passwords remain enforced.

### Aminet submission checks

- Amiga packaging and Aminet upload preflight enforce the 40-character `Short:`
  description limit before submission, including updates to existing entries.
- Aminet release checks enforce the linked upload/readme rules, including
  first-line descriptions without product/platform/version text, LF-only
  metadata, mandatory fields, stable filenames, exact replacement entries,
  Unix LhA integrity tests and weekly updates with a changed version. Release
  preparation includes the content/licensing checklist.

### AI comparisons, map discovery and tactical briefings

- Direct candidate-versus-baseline AI matches use identical maps/seeds with
  swapped sides, independent policy workers and simulation checksum checks.
  Complete pairs produce scores, CSV/JSON diagnostics, replays and uncertainty
  intervals that resample entire map/seed clusters.
- The desktop/Apple TV community map gallery adds server-side world/mode filters,
  name/author search, catalogue pages beyond 120 entries and locally saved
  favourites scoped to the selected gallery service. Requests remain cancellable.
- Lobby tactical briefings show a public terrain sketch, spawn areas, objective
  rules, lives and time limits on desktop, Apple TV and AmigaOS. Random-map previews
  reserve the actual starting seed; map/mode changes refresh the sketch. Hidden
  flag locations are omitted and the view closes when a match begins.

### Network documentation and inactivity

- Updated the networking guide for protocol 40, working late join/split screen,
  AmigaOS play, TLS, moderation and server-supplied bot inputs. Marked private
  server/replay command examples are exercised by an automated documentation check.
- Configurable lobby AFK warnings and away status prevent absent players from
  blocking starts or retaining the lobby host role. Optional match inactivity
  removal returns players to the lobby while retaining their reserved tank.
- Loading, reconnect/resync catch-up and spectating are excluded from AFK timers;
  keepalives and repeated old inputs do not count as player activity.

### Reliability and social polish

- Moderation records distinguish pending, completed, failed and interrupted
  actions. Restriction changes and their receipts commit in one SQLite transaction;
  startup recovery resolves journal intents against those receipts.
- Public bans/mutes require database persistence. Failed writes do not appear as
  active restrictions on the website; unfinished kicks remain explicitly uncertain.
- Cloud players can block/unblock usernames. Blocking removes friendships and
  invitations and prevents further requests/invites in both directions.
- Social panels refresh in the background, preserve selection/confirmation,
  display action feedback and show pending activity badges in menus. Desktop and
  Apple TV requests cancel safely across account changes and sign-out.
- Automatic match entry closes social/admin text entry so menu focus cannot
  capture gameplay controls.
- Quiet menu notifications report requests, invitations and accepted friendships;
  social polling and notifications pause during gameplay.
- Server health includes journal depth, unfinished records, oldest wait, cloud
  contact, database errors and build information. Private diagnostic JSON files
  omit credentials, account IDs and player identities.

### Dedicated server administration

- Public server owners cannot be kicked or banned by delegated cloud admins.
- Moderation commands are saved to a private on-disk journal before taking
  action, then uploaded in order with duplicate-safe retries after outages/restarts.
- Temporary bans and manual chat mutes support reasons, expiry, paged lists and
  offline removal. SQLite restrictions survive restarts.
- Owners and admins can moderate through a keyboard/gamepad panel, with player
  selection, confirmation, duration/reason choices and refreshed permissions.
- Cloud friends use mutual acceptance; public-server join/watch invitations work
  across desktop, Apple TV and AmigaOS clients while retaining server passwords.
- Ownership changes update connected player permissions without a restart.
- A disposable Linux deployment test exercises actual systemd installation,
  trusted HTTPS account authentication, UDP clients, public/private passwords,
  owner protection, admin revocation and restart recovery.
- Strict C99 Linux builds expose the POSIX declarations required by replay
  timestamp metadata and the DNS cancellation test.

### Tank combat

- Classic gameplay inspired by Fire Power (1987), with flag capture, prisoner
  rescue, destructible bases, garages, turrets, gates and mines.
- Eight worlds: Classic, Moon Base, Winter, Desert, Jungle, Swamp, Volcano and
  Wasteland, with world-specific artwork, soundtracks and vehicles.
- Eight modes: Classic, Capture the Flag, Conquest, Hardpoint, Team Deathmatch,
  Kill Confirmed, Annihilation and Warlord.
- Enhanced-world weather, day and night lighting, ice, oil spills and optional
  power-ups. Classic retains its original handling and three-tank selection.
- Nearby radar with flags and checkpoints, combat effects and a laughing-skull
  tank-loss animation.

### Interface polish

- Replay downloads accept both LF and CRLF recordings in versions 1 and 2,
  retaining full replay validation before a download is kept.
- Desktop settings and profiles use checked atomic saves with a private backup
  and visible errors when a write cannot complete.
- Desktop and Apple TV browser, gallery, replay and account requests abort their
  active transfer when cancelled; request content types are isolated per call.
- Replay libraries cache derived metadata and search the whole collection before
  paging results: 128 entries per desktop page and 64 per AmigaOS page.
- Overview terrain textures update only after terrain, dimensions or palette
  changes; dynamic tank, helicopter and flag markers continue updating each frame.

- Cloud sign-in and server replay downloads can be cancelled without blocking
  menus; late results are discarded and downloaded recordings are validated.
- Server filters and sorting are saved across visits and restarts.
- Chat flood limiting initializes its refill clock before calculating elapsed
  time, including on servers running for more than 24 days.
- Replay libraries scan and read metadata in background workers, with search,
  favourites, map and mode filters on desktop and AmigaOS.
- Cloud preference conflicts offer cloud/device choices with fresh revision
  checks; expired credentials continue to require authentication.

- Amiga Installer detects upgrades, includes third-party notices and preserves
  profiles, existing maps/music, replays and existing Workbench icons.
- AmiSSL requirements match the 4.x API, with distinct network, certificate and
  TLS installation diagnostics.
- Desktop map gallery previews and downloads run in the background, with
  cancellation, retry and protection against late writes and map replacement.
- Desktop server filters cover compatibility, capacity, password and mode, with
  ping/player sorting and keyboard or gamepad controls.
- Replay libraries show map, mode, duration and recorded winner; local names
  and favourites protect saved matches from automatic cleanup or replacement.

- Amiga match reconnects retain the player's identity and server password and
  catch up automatically after a temporary interruption.
- Desktop server browsing and Quick Match fetch in the background, with
  cancellation, refresh and retry feedback.
- Replay timelines mark flag captures, checkpoints, rescues and tank losses;
  keyboard and gamepad controls jump between events with bounded seeking.
- Steady menu focus and disabled-state styling shared by settings, profiles,
  pause screens and multiplayer actions; controller prompts follow the input
  device and use Xbox, PlayStation or Amiga button names.
- Explicit connection, queue, map-download, catch-up and waiting states, with
  cancellation during interrupted matches.
- Visible cloud save/pending states and retry controls. Amiga cloud saves run
  in a separate helper, retain local changes and retry when back in the menus.
- Brief team-coloured flag, checkpoint and rescue notifications; seeking or
  catching up a replay does not flood the screen with old events.
- Persistent High Contrast and Reduced Flashes graphics options. Essential
  projectiles, objective markers and capture progress remain visible.

### Players and online games

- macOS, Windows and Linux desktop clients, plus a native 16-colour AmigaOS
  client for 68040 and 68060 systems.
- Local split screen for up to four desktop players or two Amiga players.
- Dedicated-server network matches for up to eight tanks including bots, with
  team selection, ready status, chat, host/admin roles and team leaders.
- Server-run bot decisions, spectators, match rejoining, public server listings
  and private connections.
- Local and cloud profiles, public-server account authentication, Apple TV PIN
  pairing, configurable keyboard layouts, controllers and on-screen text entry.
- Configurable tank lives and match lengths up to 30 minutes; tactical team
  orders in enhanced team modes.

- Public dedicated servers sign in to a cloud owner once, store a private scoped
  credential and automatically grant the owner and delegated cloud admins access.
- Owners manage each server's administrators and revoke its credential on the
  account website. Role changes apply to connected players; public servers use
  cloud roles while private/code servers retain password administration.

### Tools and community

- Amiga LHA packages use checked level-0 headers with slash-separated paths for
  compatibility with OLHa 0.4.4 and Unix LHa.

- Amiga packages use the shared AmiRocket drawer/installer icons and stage
  a Workbench installer, launchable clients and checked LHA in the builds folder.

- Account pages list signed-in browsers and game clients with last activity,
  individual sign-out and sign-out everywhere. Schema 19 tracks these sessions.
- Map validators report objective route distances. Standalone fairness reports
  combine routes, possible bottlenecks and verified tournament death hotspots.
- Map editors with object categories, team areas, metadata, overview navigation,
  playability checks and recovery drafts.
- Built-in maps and a community map gallery with sharing and previews.
- Match replays, training, field challenges, controller diagnostics and benchmark.
- Dedicated-server configuration, statistics and service installation tools.
- Public website with screenshots, map gallery, match history, leaderboards,
  build guides and tagged-release downloads.
- Release automation for tagged repository releases and optional Aminet
  submission, with binary packages, installers and individual checksums.
