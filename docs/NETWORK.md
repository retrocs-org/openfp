# Network play

OpenFP uses server-relayed deterministic lockstep. Dedicated servers provide
lobbies, chat, teams, spectators, late joining, reconnects, match statistics and
replays. macOS, Windows, Linux, Apple TV and AmigaOS clients share the protocol;
real-device release checks are tracked separately in [TESTING.md](TESTING.md).

## Architecture and compatibility

The current wire protocol is 41; the oldest supported protocol is 40.
`NET_PROTOCOL` and `NET_PROTOCOL_OLDEST` in `src/common/net.h` are authoritative.
Update clients and dedicated servers together when the protocol or simulation
rules change. The handshake checks both protocol compatibility and the rules
fingerprint, and explains which side needs updating when they disagree.

The core in `src/core/` uses integer arithmetic and deterministic random streams.
The same match setup and official inputs produce the same game on each machine.
The server runs the simulation and decides online bot commands. Each client
sends only its human players' button bits; the server validates their slots,
chooses the official inputs and broadcasts them. Clients run those official
inputs and send checksums every 50 ticks.

The server chooses an input delay between 2 and 12 ticks (40–240 ms at 50 Hz)
from the players' round trips. A late input may hold up a tick for at most
250 ms; after that it counts as no buttons. A client whose checksum differs
rebuilds the match from recorded official history. A third mismatch in the same
match drops that client. An 8-second connection timeout is separate from AFK
handling: connection packets prove reachability, not player activity.

This catches modified simulation results such as armour or scores and keeps
match results under the referee's control. Lockstep does not hide the simulated
world from a modified client, nor prevent input automation. Replays and
server-side statistics help review those cases. There is no client-side rollback
implementation: replaying history is used for catch-up and resynchronisation.

| Piece | Implementation |
|---|---|
| Match setup and simulation | `src/core/match.[ch]`, `src/core/game.[ch]` |
| Official bot inputs | `src/core/ai.c`, `src/common/server.c` |
| Protocol and sockets | `src/common/net.[ch]` |
| Shared server and client | `src/common/server.[ch]`, `src/common/client.[ch]` |
| Dedicated server, persistence and cloud worker | `src/server/` |
| Replay recording, verification and viewer | `src/common/replay.[ch]`, `ofp_match`, in-game REPLAYS |
| Loopback integration tests | `tests/test_net.c`, `tests/test_lobby.c`, `tests/test_afk.c` |

New recordings use `OFPREPLAY 2` and include official player and bot commands.
Version 1 recordings retain their original local AI behavior. Recordings without
`arena_spawns=1` retain the previous arena starting positions.

## Playing

Choose **NETWORK GAME**, then **QUICK MATCH**, **FIND SERVERS**, or **JOIN** by
address or join code. Dedicated servers host network matches. Local split screen
and remote players can share a match, within its map capacity of up to eight
human and bot tanks. Each local network player connects with its own profile.

Public servers require cloud accounts authenticated by the public-web account
service. Private and join-code servers accept local and cloud profiles. Every
player must also supply a server's join password when one is configured,
including owners and admins. See [ACCOUNTS.md](ACCOUNTS.md) for cloud sign-in,
public-server ownership and scoped credentials.

In a running match, **Join** takes an available bot/departed slot or returns you
to your reserved tank; **Watch** follows the match when spectators are allowed.
The client downloads the map if needed and rebuilds the current game from its
official history. The in-game replay viewer and AmigaOS network peer are
implemented. TLS listing requests use libcurl on desktop/server builds, the
platform HTTPS transport on Apple TV and AmiSSL on AmigaOS.

## Dedicated servers

### Building only the server

    cmake -S . -B build-server -DOFP_BUILD_SDL2=OFF
    cmake --build build-server          # ofp_server and ofp_match; no SDL needed

openSUSE Leap 16 is the preferred Linux server platform; the server also builds
on macOS. SQLite 3 is used for the statistics, leaderboard and chat log. On
openSUSE, install `sqlite3-devel`; macOS includes it. See [BUILDING.md](BUILDING.md)
for the complete dependency and build commands.

**https.** The game and the server talk to the listing over https when they're built
with libcurl: macOS has it in its SDK; openSUSE Leap 16 needs `libcurl-devel`
and `ca-certificates`. Other distributions need equivalent packages. cmake says `https for the listing: libcurl …`. Without it
(`-DOFP_WITH_CURL=OFF`), the desktop client and server use the built-in HTTP
transport for listing requests. `ofp_server --check` reports the available transport.
For a listing with a certificate from a private CA, set `OFP_CA_FILE=/path/ca.pem`.
The native AmigaOS Public list uses AmiSSL 4.x instead of libcurl; build it with
the AmiSSL SDK and install its libraries and certificates on the Amiga. Private
connections by address need only a running TCP/IP stack.

Without SQLite the server still builds and runs, without stored statistics or chat
history (`-DOFP_SERVER_SQLITE=OFF` disables that storage explicitly).

### Running it

For a private test server, run these commands from the repository root. The
configuration deliberately disables listing and STUN requests.

<!-- network-smoke: private-check -->
```sh
cat > server-private.cfg <<'EOF'
name = OpenFP private test
public = no
port = 29870
mode = versus
world = desert
min_players = 2
max_players = 8
fill_bots = yes
stun_server =
database =
log_file =
diagnostics_file =
afk_lobby = 180
afk_match = 0
afk_warning = 30
EOF
./build-server/ofp_server -c server-private.cfg --check
```

Start it in the foreground; Ctrl-C stops it:

<!-- network-smoke: private-run -->
```sh
./build-server/ofp_server -c server-private.cfg
```

For a public server, copy `server.cfg.example` to `server.cfg`, edit its name,
listing settings and join password, then connect its cloud owner once:

```sh
./build-server/ofp_server -c server.cfg --pair
./build-server/ofp_server -c server.cfg --check
./build-server/ofp_server -c server.cfg
```

`--pair` redeems a one-time setup PIN from Account → My servers over HTTPS and stores a private, scoped 90-day credential.
The website manages the server's owner and delegated admins. `--check` is an
offline configuration/credential check; it does not authenticate to the website.
For service installation and refresh commands, see [BUILDING.md](BUILDING.md)
and `scripts/refresh-openfp-server.sh`.

Check the installed versions and protocol:

<!-- network-smoke: versions -->
```sh
./build-server/ofp_server --version
./build-server/ofp_match --version
```

Create and verify a short deterministic bot replay:

<!-- network-smoke: replay -->
```sh
./build-server/ofp_match bots --seed 42 --world desert --ticks 250 --out network-smoke.ofprep
./build-server/ofp_match verify network-smoke.ofprep
```

CTest's `network_docs` check runs the marked examples in a temporary directory,
starts/stops the private server and compares the documented protocols with the
header and `--version` output.

`server.cfg` sets everything: the name and message of the day, the UDP port,
a password (or none), the most people in the lobby (`max_players`) and how
many ready players start a match (`min_players`), the countdown, the game
(versus or together, the computer tank, world, time, a map file or random,
the original's camp), whether to publish the server (`public`, `listing_url`,
`public_host`), the SQLite database, whether to keep the chat in it
(`chat_log`), the log file and level, and a folder for replays. Logs go to
the log file (timestamped, by level) and the console (`--quiet` for only the
file). Stop it with Ctrl-C or SIGTERM; a public server takes itself off the
listing as it goes.

### The lobby

The lobby shows each player's portrait, tank, readiness, and latency in
milliseconds. Use **Left/Right** to choose a team and **Up/Down** to pick a
tank. Players move to the Camp, Auto, or Fortress column as they choose.
Each map sets the match capacity, up to eight tanks including bots.

Bot rows show the slots the server expects to fill. They adjust as humans
join or leave.

The first human to choose Camp or Fortress leads that team. The roster uses
a cap for the team leader, a flag for the host and a shield for an authenticated
administrator. A pilot can show several badges. Click the team heading or select it with **Tab** and
press **Enter** or **Fire** to open the rename popup. On a gamepad, use the
right shoulder button (Forward on CD32) to focus buttons and **A** or
**Fire** to select. **F3** opens the popup for your chosen team. In the desktop
popup, use the arrow keys or your movement bindings to move and **Fire** to
select a key. **Enter** saves the name. Names can be up to 11 characters.

Team leaders can rename their own team. The lobby host and an authenticated
admin can rename either team. From chat, use `/teamname NAME` for your
current team or `/teamname #1 NAME` and `/teamname #2 NAME` to target Camp
and Fortress. If a leader leaves or changes teams, the next human who
joined that team takes over.

On desktop, click **Chat** or focus it with **Tab** and activate it with
**Enter** or **Fire**. Press **Enter** to send or **Esc** to leave the field.
Select **Keyboard** or press the left shoulder button to open the on-screen
keyboard. Press **F1** to toggle ready and **F6** to see the leaderboard.
On AmigaOS, **Fire** or **Enter** toggles ready when no button is focused.
Use **Tab** or the CD32 shoulder buttons to focus **Chat** or **Keyboard**.
Select **Chat** with **Enter** or the keyboard Fire key to type, or press **T**
(**Shift+T** if T is bound to Player 1). Select **Keyboard**, or use joystick
Fire on **Chat**, for the on-screen keyboard. The chat and team rename keyboards
both use Player 1's directions and Fire.

Type a player's name or its prefix and press **Tab** to complete it. Messages
addressed with `@Name` or starting with `Name:` are highlighted for that
player. Use `/slap NAME` for a playful chat message. On desktop you can also
double-click a player's name in the roster.

The first human to connect is the lobby host. With `auto_start = no`, the
host or an authenticated admin can choose **Start**, press **F7**, or send
`/start` once the lobby meets `min_players` and every other human is ready.
The player who starts the match counts as ready. If the host disconnects,
the longest-connected player takes over.

With `auto_start = yes` (the default), the countdown starts when everyone
is ready and there are at least `min_players`. The server records the
results and sends players back to the lobby.

In an online match, choose **Back to Server Lobby** in the pause menu to
keep your connection. Use **Join** or **F5** to return to your reserved
tank while the match is still running. If you've lost all your tanks, you
can wait in the lobby or choose **Watch** (**F2**) on servers that allow
spectators. You can play again when a new match begins.

### Running a server: the console, the chat, reloading

The terminal `ofp_server` runs in takes commands; type `help`:

| Command | What it does |
|---|---|
| `health`, `diagnostics [FILE]` | health summary; private diagnostic JSON export (export is console-only) |
| `status`, `players` | the server and who's on it (with their round trip) |
| `say TEXT` | a line in everyone's chat |
| `kick NAME [REASON]`, `ban NAME [REASON]`, `unban NAME` | kick, permanent ban, or remove a ban (public servers use cloud identity; private servers also use address) |
| `tempban NAME 10m REASON` | ban for a duration from 1 second to 7 days (`s`, `m`, `h`, `d`) |
| `mute NAME 10m REASON`, `unmute NAME` | suppress chat until expiry, or remove a manual mute |
| `bans [PAGE]`, `mutes [PAGE]` | active restrictions, one per page with reason and temporary/permanent marker |
| `bots N` | computer players from the next match |
| `start` | start now with whoever is ready |
| `restart` | end the match that's on; back to the lobby |
| `maps`, `map N`, `map next` | the rotation, and the next map |

On private and join-code servers, with `admin_password` set, a player who types `/login PASSWORD` in the chat can use the
same commands there (`/kick Bob`); everybody can use `/maps` and `/vote N`. The replies
go to that player alone. `kill -HUP` makes the server read `server.cfg` again (all but the
port), and the maps with it, between matches.

Owners and admins can also choose **Admin** in the lobby. Direction controls
select a player/action, duration or list page and reason; **Send command** asks for
confirmation before a targeted action. Enter a username to unban or unmute someone
who is offline. Server-side permissions are checked on every command. Delegated
admins cannot kick, ban or mute the public server owner. Manual mutes follow the
profile across reconnects and do not replace automatic flood limiting.

Public bans/mutes require SQLite persistence and commit an audit receipt with the
restriction. Failed writes roll back and are reported as failed. Private-server
restrictions persist in SQLite when configured; without SQLite they are held in
memory until restart. Durations use wall-clock expiry, so restarting does not
extend them. Public-server moderation is journalled before action and delivered
to the owner's private web history in order; see [Accounts](ACCOUNTS.md).

The password itself never crosses the network: the game asks the server for a challenge
(`/login`), the server sends a fresh random one, and the game answers with the SHA-256 of
`challenge:password` (`/login-proof ...`), good once and for a minute; wrong answers count
like wrong server passwords (blocked for a while after a few). A game from before this sends
the password in the clear; the server refuses it unless `admin_plain_login = yes`.

### Monitoring

`status_file` gets a small JSON document every 10 seconds (people, playing, watching,
matches, the map, the input delay, packets and bytes in and out), and `metrics_file`
the same in Prometheus' text format, ready for node_exporter's textfile collector.
(`ofp_desyncs` counts the players who went out of step.)

**Replays and desyncs on disk:** `replays = folder` keeps every match's replay; the newest
`replays_keep = 500` and no more than `replays_max_mb = 1000` stay, the oldest are deleted
as new ones come. A player out of step leaves `desync-*.ofprep` (the match) and
`desync-*-server.txt` (the server's state at that tick) in the server's folder, and the log
says which build their game is (the same as the server's or not: a different build is a
rules difference, not a bug in either); the newest `desyncs_keep = 40` are kept. Their own
game writes its state too (`desync-...-game.txt`): `ofp_match diff` shows where they part.

**IPv6:** the game and the dedicated server open one socket for IPv4 and IPv6 both (a
dual-stack socket; on a system without IPv6, an IPv4 one as before; `OFP_NO_IPV6=1` forces
that). A name with both kinds of address is reached over IPv4, one with only IPv6 over IPv6.
An IPv6 address is typed `[2001:db8::1]:29870` (or bare, without a port); the web site takes
servers by IPv6 as well. Rate limits and bans count an IPv6 player by their /64 network (one
household), an IPv4 one by their address. The Amiga stays on IPv4. A dedicated server
announces itself to the listing over IPv4 when it can (then any way): the listing lists a
server by the address its announcement comes from, and IPv4 is the one every player reaches;
give it a `public_host` name with both A and AAAA records and IPv6-only players reach it too.
`test_net` plays an IPv6 player and an IPv4 one on one server over `::1` where the system has
IPv6, and checks the address handling everywhere.

**A full server has a queue:** a player who finds it full waits in line (the game says which
place, and asks again every five seconds; Esc gives up); when a place frees, the first in line
gets it, then the next. Someone not heard from for 15 seconds leaves the line.

**Join codes:** the listing gives every server a six-character code (a letter first, a digit
fourth: never mistaken for a name), the same for the same address. Type it in JOIN instead of an
address. `public = code` in `server.cfg` keeps a server off the list but still gives it a code (the
server's log says it): for friends only. (`action=join&code=...` on the listing; a server needs to
be reachable from the internet, as for the list.)

**Through routers (NAT traversal):** a server or a game hosted at home, behind a router with no port
forwarded, can still be joined by its code. It asks a STUN server (`stun_server`, Google's public one by
default) how the internet sees its socket, and tells the listing; a player joining by the code asks the
same of their own socket and leaves that with the listing (`action=punch`; their address is the one their
request comes from, so nobody can make a server send to someone else). Every three seconds the server
fetches who wants in (`action=punches`) and sends each a few packets: that opens its router to them while
their game knocks, and the two meet. Most home routers allow it; two of the strictest kind (symmetric NAT,
some mobile networks) don't, and then a forwarded port is still the way. A dedicated server does this with
`public = code`; a game hosted in the game always, showing its JOIN CODE in the lobby
(`OFP_NO_TRAVERSAL=1` turns it off). Website: migration 13.

**Sides by round trip:** players who don't ask for a side are placed the farthest first, each onto
the side with fewer players or, as many, the lower total round trip: slow connections spread over
both sides.

**An empty server sleeps:** with nobody on it, it waits for a packet (or a tenth of a second)
instead of waking 500 times a second.

**The game closed in a match** (a crash, a power cut): started again within 15 minutes, it
says "BACK INTO YOUR MATCH ON ..." and joins that server again; the profile's key gets its
place back, as after a dropout.

### Maps: one, a rotation, a vote

`map = a.ofpmap` plays one map; `maps = maps/` (every `.ofpmap` in the folder, by name) or
`maps = a.ofpmap, b.ofpmap` a rotation, `in order`, `random` (never the same twice in a
row) or by `vote` (players type `/vote N`; most votes wins, no votes means the next in
order). The lobby shows the next map. Games keep every map they download in their own
maps folder (`net-<content id>.ofpmap`): the next time, nothing is downloaded, and the
map shows up under MAP for playing alone and in the editor.

### Starting, sides, watching

`start_after = 30` with automatic starts: once `min_players` are ready, the match starts 30 seconds later
whether or not the rest are (the lobby counts down). In team modes, **Left/Right**
selects Camp, Auto or Fortress. The server balances both teams, including bots,
and honors preferences as far as the map's garages and team sizes allow.
On desktop, someone in the lobby while a match is on can watch it (F2): the game
catches up on the match and follows it live, Tab switching between the tanks, Esc going back.

### Tactical briefing

**BRIEF** in the lobby requests an authenticated, rate-limited public battlefield
sketch. The optional `NM_BRIEFREQ` / `NM_BRIEF` messages carry a 32×32 terrain
thumbnail, spawn/objective markers and match rules; no full game state or hidden
flag locations are transmitted. Replies are bounded by `NET_MAX_PACKET`, matched
to the current request sequence and refreshed while the view is open.

The server caches the sketch and reserves its seed for a random battlefield.
`start_loading` rechecks map/mode/rematch settings before reusing that seed.
New clients can still join older protocol-compatible servers, which simply lack
the optional briefing. Opening the view neither readies a player nor bypasses
cloud authentication or the server password. `briefing` exercises exact random
preview terrain/seed, public markers, config refresh and automatic close.

### Inactive players (AFK)

`afk_lobby = 180` marks a player away after three minutes without a meaningful
action. Away players stay connected but are unready, excluded from automatic
start readiness and minimum-player counts, and cannot hold the lobby host role.
The next active player becomes host. Ready players can then start without an
absent player. Away players are never silently added to a match.

`afk_match = 0` disables match inactivity removal by default. Set it to a number
of seconds, for example `300`, to return an inactive player to the server lobby.
Their tank stays in the match as after choosing **Back to Server Lobby**; their
reserved tank and match statistics are preserved. They may choose **Join** to
return or **Watch** when spectators are allowed. This is not a kick or ban and
does not grant an automatic win. Use updated clients to receive this automatic
return-to-lobby instruction. On shared-screen clients, returning the primary
player returns the local group to the lobby, as with **Back to Server Lobby**;
returning a secondary player leaves the others playing.

`afk_warning = 30` sends a private chat warning before either timeout. Zero
turns warnings off. If the warning interval is too long, it is shortened to half
the timeout. All three settings use seconds, accept 0 to disable their feature,
and are capped at 86400 seconds. Reloading settings starts a fresh grace period.

Changing Ready, tank, team or avatar, sending accepted chat, or issuing a rematch
choice counts as activity. During a match, fresh movement/fire/mine input counts,
including holding a control. Repeated old input packets, keepalives, checksums,
round-trip changes and chat acknowledgements do not. An away player's unchanged
Ready packets cannot opt them back in: change Ready or another choice, or chat.

Map loading, reconnect/resync catch-up, eliminated players, spectators and people
waiting in the lobby for a running match to end are exempt. Match play begins
with a fresh grace period. Waiting or aiming without pressing buttons looks like
inactivity to the server, so match removal is an explicit operator choice.

### In the match

T (or Enter) opens the chat line during a match. The last lines
show at the bottom of the view for a few seconds. The round trip to the server is shown in
the top right. The **input delay is chosen per match** from the players' round trips:
2 ticks (40 ms) on a LAN, up to 12 over a long distance; the old fixed 4 was a compromise
for both.

### Several players at one machine

Sign in the local players before joining: up to four on desktop, two on AmigaOS.
Each uses its own profile and connection, sharing the screen during the match.
In the desktop lobby, **Tab** selects which local player's choices the keyboard
controls; that player's gamepad can change their choices directly. A server's
`max_per_address` (four by default) counts every local network connection.
Public matches require a cloud profile for each player.

### A time limit per match

`time_limit = 10` in `server.cfg` ends each match after ten minutes.
The allowed range is **1–30 minutes**, with a default of **20**. Zero selects the
default; values above 30 are capped. Matches cannot have unlimited time.
`on_time_up = points` awards the win to the side with more points (equal points
are a draw); `draw` always declares a draw. These settings travel with the match
and are recorded in its replay.

`lives = 5` sets the starting tanks per player, from 1 to 99. Use
`lives = unlimited` for unlimited respawns (the value `0` is accepted as an alias).
The same allowance applies to humans and bots. Unlimited lives do not remove the
time limit. The lobby shows the time limit and the in-game clock counts down.
For local desktop games, use Settings → Game Options or `--time-limit 10`.

### Ratings, the web site's leaderboard and match history

Every finished match with a winner is **rated** (Elo, side against side). A side's
strength is its members' average rating; computer players count by their level (easy
1200, normal 1500, hard 1800), as does the enemy tank in co-op. Beating a stronger side
earns more than beating a weaker one, losing to a weaker side costs more, and new players
move faster (K 40 for their first ten matches, then 24). Everyone starts at 1500; a match
without a winner changes nothing. The lobby's leaderboard is sorted by rating.

A public server sends its top 10 with every announcement, and with `share_matches = yes`
(the default) every finished match: map, mode, winner, everyone's side, kills, score and
rating change, and, with `share_replays = yes`, the replay. The web site shows them on
`/server/` (each server's best three), `/leaders/` (the best across servers) and
`/matches/` (the history, with replays to download; `ofp_match verify` plays one back).
The listing only takes a match from a server it lists, from that server's own address,
and validates its scoped public-server credential over HTTPS.

Admins can also end a match with a winner: `win camp` or `win fortress` (it counts for
the ratings).

### Computer players

`allow_bots = no` in `server.cfg` turns them off altogether. Otherwise `bots = 2` adds
two computer players to every match (up to seven, within map capacity); `fill_bots = yes`
fills the available map capacity instead, so one person can play with a full
roster of bots. `bot_level` is easy, normal or hard. In versus they take places like
people do with balanced sides; together, they're on your side against the
enemy tank. Each gets a garage of its own (a side's garages set the limit), and they
don't appear in the statistics or the leaderboard. The server drives their tanks and sends their official button commands alongside
human inputs, so all clients agree without running their own online AI. The
lobby shows how many will come along. Configure them on the dedicated server.

### Who's who: player keys

Every game makes itself a random 32-byte **player key** the first time it goes
online and keeps it in `settings.ini` (`player_key`). From it, and each server's own
id, it makes a **verifier** for that server; servers never see the key, and no two
servers see the same verifier. The first time a key visits a server it registers its
verifier; after that it proves itself on every visit with SHA-256(cookie, verifier),
so an eavesdropper can't replay it.

A **name belongs to the first key that used it** on a server. Someone else calling
themselves "Ace" there gets "Ace2", so nobody can collect another player's statistics
or leaderboard place. The dedicated server keeps keys and names in its database (tables
`keys` and `names`) along with its own id and secret (`meta`), so they last across
restarts. Without a database, or when hosting in the game, they last as long as the
server runs. Keep `settings.ini` if you care about your name on a server: a new key
is a new player.

### Rejoining after a dropout, and resync

A player who drops out of a match keeps their place. The tank stands still, and the
match doesn't wait. When the same key comes back (the game retries on its own for 90
seconds and shows RECONNECTING), the server puts them back in their tank. The game
then plays the whole match again from the start, at full speed, from the server's
record of every official tick (HISTREQ / HISTORY), until it's caught up. Because the
simulation is deterministic, that rebuilds exactly the same game: no snapshot has to
travel, and machines of any kind agree.

A player whose checksum disagrees with the server's is **resynced** the same way:
their game starts over from tick 0 and catches up, while the match goes on for
everyone else. Twice is forgiven; out of step a third time in one match, and that
player is dropped from the match, but the match isn't stopped.

### Not an amplifier, not easy to flood

* **Queries must be padded** to 160 bytes (`NET_QUERY_MIN`) and are answered with
  less than that, at most 5 a second per address and 300 a second in all. A forged
  sender address can't turn a server into a flood aimed at someone else.
* **Joining starts with a cookie.** A HELLO from an address the server hasn't checked
  gets only a 29-byte COOKIE (smaller than the 160-byte HELLO): a token made from a
  server secret, the address and the time. Only a HELLO carrying that token is taken
  further, so forged addresses can't take lobby places. Cookies change every 30 seconds.
* **Every later packet carries a session token** (protocol 41 on). The WELCOME ends
  with 8 random bytes, made fresh for each sign-in and each return after a dropout;
  the client appends them to every packet after its HELLO, and the server drops a
  packet whose last 8 bytes don't match. Someone who can forge a player's source
  address therefore still can't send that player's BYE, INPUT or CHAT. Protocol 40
  games still connect, identified by address alone as before.
* **At most `max_per_address` people** (4) from one address at once.

### Backups, webhooks, achievements

* **Backups:** `ofp_server --backup FILE`, `backup [FILE]` in the console, and with
  `backup_dir` a copy every `backup_every` hours (24), the last `backup_keep` (7) kept.
  SQLite's online backup: a consistent copy while the server runs.
* **Webhooks:** `webhook_url` posts to a chat room (Rocket.Chat, Slack, Mattermost, Matrix's
  hookshot: `webhook_format = text`; Discord: `discord`) when the server opens and closes,
  and when a match ends: who beat whom, the ratings, and achievements earned.
* **Achievements:** ten of them (`src/common/achieve.c`), the same in the game and on
  servers. A server keeps everyone's totals (table `awards`), announces new ones in the
  lobby's chat and the webhook, and sends them to the listing with the match, where they
  show on the player's page. The game keeps your own at this machine.

### Favourites, recent servers, friends

In FIND SERVERS, F marks a server as a favourite (+); favourites come first, then
servers you joined lately (>). Servers announce who's on them, so the list also shows
where your cloud friends are: a green dot on the row, FRIENDS HERE when you
select it, and how many are online at the top. Cloud accounts cache their accepted
friends locally; local profiles retain the recent-player list. Open **Cloud friends**
from the network menu or **F4 / upper face button** in the desktop server browser
(**F6** on AmigaOS) to manage requests and public-server join/watch invitations.
See [Accounts](ACCOUNTS.md#cloud-friends-and-invitations).

### QUICK MATCH

NETWORK GAME → QUICK MATCH asks the server list and joins the best open game: the right
version, no password, room; people waiting in a lobby first, then a match on with room,
then the fullest open server; a friend there counts for more, a long way away for less.
If you're rated (a server's leaderboard knows your name: the listing's `action=rating`
gives the best of them), games whose players are near your rating come first: the listing
sends each server's players' average rating as the last column of its text list.

### A server's last match, in the game

FIND SERVERS → **L** fetches the selected server's newest match that has a replay from the
listing (`action=matches`, then `action=replay`), keeps it in `replays/` (as WEB ... in
REPLAYS) and plays it.

### Watching replays on the web site

`/replay/?id=N` plays a match from the history in the browser, with the game's own core
built as WebAssembly (`tools/build_web.sh`: clang, lld and wasi-libc), so it goes exactly
as the match went. A replay file of your own can be dropped on the page.

### The same game everywhere

Lockstep needs every build to compute the same game. The core is plain C99 with no
floating point; arguments with side effects (random draws) are never put two to a call,
since compilers may evaluate them in any order. `tests/replays/` holds replays recorded
by a GCC build on Linux, and every build's ctest plays them back to the same checksums:
on macOS (clang) that's the check that a Mac and a Linux server agree.

### Versions

A game and a server talk when each one's protocol is at least the other's *oldest*
(`NET_PROTOCOL`, `NET_PROTOCOL_OLDEST` in `src/common/net.h`). See the compatibility
section above for the current values. From
protocol 8 on, a change that only adds fields at the end of a message keeps the oldest:
older builds read what they know and skip the rest. Only a change that breaks a message
raises it. When they can't talk, the server says so in a BYE every build can read (its
protocol, its oldest, its version), and the game explains which side needs updating:
"this server needs a newer OpenFirePower 0.1: openfp.retrocs.org", or "this server
runs an older OpenFirePower: it needs updating". The server list marks old servers.

The game also asks the listing once at start for the newest release
(`/api/?action=version`; discovered from published tagged GitHub releases) and says so in
the menu when it's older. `check_updates=0` in `settings.ini` turns that off.

### Joining from the game

The game is a client: games are hosted by the dedicated server, `ofp_server` (Linux,
macOS). NETWORK GAME → QUICK MATCH and FIND SERVERS use the public listing; SERVER
(an address, `host` or `host:port`), PASSWORD if it asks for one, and JOIN reach any
server directly, listed or not, on the internet or your own network. Everyone signed in (see GAME.md) joins, each with their own profile's name and key, on the
same machine: two side by side, three or four a
quarter each (an empty quarter shows the whole map), each with their own keys or pad,
each a player of their own on the server. In the lobby use **Tab** to select a
local player, the arrows to choose their team and tank, and **F1** to toggle
ready. The server's `max_per_address` (4) has to allow them. Local split screen
for up to four, with no server, is LOCAL GAME on the first page.

### Joining a match that's on

While a match is on, the lobby shows the free places: computer players' tanks, and the
tanks of players who left more than 30 seconds ago. F5 joins: the server hands the tank
over in the official ticks (a takeover bit, so every machine and every replay switches
it from the computer to the person on the same tick), and the game catches up from the
start and plays on. Someone who joins late is counted in the statistics but not rated.

### Limits

* **Guessing passwords:** five wrong passwords (the server's or the admin's) from one
  address within a minute, and the server doesn't answer that address for a minute.
* **Flooding the chat:** five lines at once, then one every 1.5 seconds. Lines beyond that
  aren't passed on (the sender sees "too fast: not sent"); keep at it and it's 30 seconds
  of being muted.
* **Watching:** `allow_watching = no` turns it off; `spectator_delay = 30` shows watchers
  the match 30 seconds late, so a teammate in the lobby can't tell their side where the
  enemy is. Players who rejoin after a dropout aren't delayed.
* **The listing:** a server may announce itself under a DNS name (`public_host`), but the
  name has to point at the address the announcement comes from. The same goes for removing
  a server and for reporting its matches, so nobody can do either for someone else's.
* **Your player key** sits in `settings.ini`, which the game writes readable by you alone
  (mode 600 on macOS and Linux, and tightened on an older file).

### Passwords

A server with a password expects SHA-256(cookie, password) in the HELLO. The
cookie (see above) changes every 30 seconds and is different for every address,
so the password never travels in the clear and an answer can't be replayed. A
wrong one is refused and logged.

### The statistics

The SQLite database holds `players` (matches, wins, losses, kills, score,
first and last seen), `matches` (when, how long, how many, the world and map,
who won), `match_players` (each player's part in each match) and, with
`chat_log = yes`, `chat`. The server leaderboard ranks the top ten by rating, then wins and score.

### Being listed

Public dedicated servers first pair with a cloud owner using a setup PIN from Account → My servers and `--pair`.
Their private `owner_file` stores a scoped machine credential; the account website
lets the owner add/remove cloud admins. Owner/admin rights are automatic for
authenticated players and refresh while they are connected. Public servers ignore
`admin_password`; a join password still applies to everyone. Private/code servers
keep password administration and need no owner. See [Accounts](ACCOUNTS.md#dedicated-servers).

With `public = yes` the server announces itself to `listing_url` every
`announce_every` seconds (and says goodbye when it stops). The listing
service (`public-website/api/`, PHP and MariaDB, at `/api/`) checks each announcement by
asking the server itself over UDP, so only real, reachable servers are listed,
with what they say about themselves. The game's **FIND SERVERS** shows that
list. Set the listing's address under NETWORK GAME → LISTING. See
`public-website/README.md` for setting it up.

Public server registration, announcements and match reports use HTTPS and a
scoped owner credential. The game/server build needs libcurl for public server
operation; see the transport and ownership requirements above.

### Core match messages

Client to server: HELLO (build, name, cookie, key id, key proof, password answer,
the verifier when registering; padded to 160 bytes); every other message from protocol 41
games ends with the 8-byte session token from the WELCOME, PING (ready / watch, tank, chat seen,
side, a time stamp, its round trip, the ticks it has),
CHAT, LEADREQ, MAPREQ, LOADED, INPUT, CHECK, HISTREQ, BYE, QUERY (padded). Server
to client: COOKIE, NEEDKEY, WELCOME (id, name, motd, the game, then the session token), PONG, LOBBY (state,
countdown, players with side, round trip and whether they play or watch, computer players,
the next map, the rotation and its votes, the start_after clock), CHAT (numbered, sent
until acknowledged; private lines are empty for the others), LEADERS, MATCH (slot or 255
for a watcher, setup, map size and hash, the tick the match is at, the input delay, the
map's content id and name), MAPDATA, TICKS, HISTORY, RESYNC, END, BYE (reason), INFO.
`LEAVEMATCH` acknowledges a particular match assignment. The optional `LOBBY`
tail includes a roster AFK bitmask and an assignment-specific return-to-lobby
instruction, repeated until acknowledged; older readers ignore that tail.
The server carries the bot-command flag in the match setup. `TICKS` and `HISTORY`
carry the official inputs for every tank, including bots. See `src/common/net.h`
for the little-endian wire format.


### Protocol 38: surfaces and power-ups

Build and install the server and every client from this source release together. The match setup carries the authoritative power-up switch; all clients simulate the same ice/oil momentum and boost timers. Set `pickups = no` to disable pickups and supply drops; `yes` permits them in enhanced worlds. Classic always disables them. Older saved replays keep their original rules.

### Enhanced team orders

Protocol 38 has an optional `NM_TEAMORDER` notification for a player's own team.
A running client sends `/order ASSIGNMENT KIND` through the acknowledged chat
channel. The server verifies the current assignment and first-human team
leadership, derives the destination, and runs bot pathfinding itself. Orders
are never accepted in Classic or free-for-all. Older protocol-38 servers do
not advertise this permission, so clients hide the action there. Update the
server binary to enable the feature; no website database migration is needed.

## Safe dedicated-server updates and recovery

Deploy the public website and run `php inc/migrate.php up` (schema 27) before
updating public daemons. `ofp_server -c server.cfg --doctor` checks configuration,
validated maps, file access, DNS, TLS, the scoped credential and listing health.
It opens no listening socket, redeems no PIN and writes no local state. Run it
from the service working directory as its service user. External UDP/firewall
reachability still needs a remote client check. `--check` remains offline.

The console command `maintenance` (or POSIX SIGUSR1) lets the current loading or
running match finish, prevents automatic/manual starts, waits five seconds in the
lobby and exits successfully. `maintenance cancel` / SIGUSR2 resumes ordinary
starts; `maintenance status` shows drain/queue status. Ctrl-C/SIGTERM remain
immediate shutdown requests. The systemd unit uses SIGUSR1 with a 35-minute stop
timeout. Updating via `scripts/refresh-openfp-server.sh` stages and checks the
build while the old process serves, then drains before replacement. A timeout or
cancel resumes the old process; failed startup restores both old binary and unit.
The default wait is 1860 seconds; `OFP_REFRESH_WAIT_SECONDS` accepts 30..7200.
An installed version without `maintenance=1` in `--features` is never sent USR1:
finish its match and stop that older service manually for the first upgrade.

With public `share_matches=yes`, completed results/replays are saved in a private
`owner_file.matches/` outbox before upload. Back it up with the owner file and
database. Reports contain player/replay data and require mode-700 directory and
mode-600 files; credentials are attached only at delivery. Outages retry with
bounded backoff, including after restart, and acknowledgements remove the entry.
The receiving service deduplicates stable event IDs in the score transaction.
Changing the current token/runtime does not invalidate queued reports. Reports
are never automatically redirected to another server identity or listing URL.

The queue retains up to 128 reports / 128 MiB (12 MiB per entry). It never evicts
an unacknowledged result. If it cannot save the current report, the daemon retains
it in memory and pauses new rounds; fix disk space/permissions before stopping.
Corrupt or mismatched queues fail startup/doctor checks and are retained for
operator recovery. Keep local statistics/replays as well: hardware failure or
forced termination before a failed disk write is repaired cannot be recovered
by an on-disk queue. Delivery timestamps follow the website's 90-day history
window. Do not enable public report sharing against an older website.

## Contribution and operational-health extensions

Deploy website schema 27 before the updated daemon. The existing player result
columns are followed optionally by weapon damage, shots, tank hits, flags,
checkpoints, objective seconds and rescued soldiers. Old uploads remain valid;
new contribution data is covered by the match-delivery payload hash and receipt.
No gameplay protocol bump is needed: report counters are excluded from lockstep.

Public announcements may include bounded format-1 health JSON. It records
maintenance state, match/moderation queue counts and ages, successful match
upload time, cloud contact and database errors. Only the owner's account pages
return this data; public server listings do not. Offline data is labelled as
last reported. Upload timestamps are unknown after startup until the first
acknowledgement. Local diagnostic JSON includes the same match-queue fields.
