# OpenFP 0.1

OpenFP is a free, open-source overhead tank combat game inspired by Fire Power
(1987), with Classic flag raids and enhanced team battles.

## Features

- Destructible bases, rescued soldiers, mines and several tank classes.
- Local split screen and cross-platform network games with up to eight tanks,
  including server-controlled bots.
- Classic and enhanced worlds, team game modes, map editors, replays and training.
- Desktop clients for macOS, Windows and Linux, and a native AmigaOS ECS client.
- Cloud profiles, public server listings, map sharing and match statistics.

## Installation

Choose the package matching your system:

- macOS: `openfp-client-macos-universal-0.1.dmg` or
  `openfp-client-macos-universal-0.1.zip`. Open the disk image or unpack the ZIP
  and copy the application to Applications. Requires macOS 11 or newer.
- Windows: `openfp-client-windows-x86_64-0.1.msi` or
  `openfp-client-windows-x86_64-0.1.zip`. Run the installer or extract the entire
  portable package on 64-bit Windows.
- Linux desktop: `openfp-client-linux-x86_64-0.1.tar.gz` or
  `openfp-client-linux-aarch64-0.1.tar.gz`. Extract the matching archive and run
  the included client. openSUSE Leap 16 is the preferred Linux platform.
- Linux server: `openfp-server-linux-x86_64-0.1.tar.gz` or
  `openfp-server-linux-aarch64-0.1.tar.gz`. Extract, copy `server.cfg.example` to
  `server.cfg`, review its settings and run `./ofp_server -c server.cfg`.
- AmigaOS: `openfp-client-amigaos-m68k-0.1.lha`. Unpack and open Install.
  Requires AmigaOS 3.0+, 68040/68060, ECS, 2 MB Chip and 8 MB Fast RAM;
  16 MB Fast RAM is recommended. Online play needs TCP/IP; HTTPS needs
  AmiSSL 4.10 or newer from the 4.x series.

Verify each download with its accompanying `.sha256` file. See the included
platform README and [documentation](https://openfp.retrocs.org/documentation/)
for client requirements, controls and server setup. Apple TV remains a preview
and is not included in this binary release matrix.

## Source and licence

[Repository](https://github.com/retrocs-org/openfp),
[tagged source for 0.1](https://github.com/retrocs-org/openfp/tree/0.1),
and [MIT licence](https://github.com/retrocs-org/openfp/blob/0.1/LICENSE).
Third-party assets retain the credits and licences in the distributed notices.
Source archives are provided automatically by the repository hosts.

## Version changelog

## 0.1 — First release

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
