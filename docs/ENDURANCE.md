# Mixed-client endurance test

Run the actual desktop and Amiga clients together on a separate private server.
This complements the headless bot tournament: it also exercises client rendering,
audio, network cleanup and reconnects. Use builds from the same source revision.

The test changes teams, sends a test chat message, readies, loads a match,
disconnects and rejoins with the same identity, checks official simulation ticks,
finishes the match and returns to the lobby. It repeats this cycle and writes CSV.
It exits with a failure status on a timeout, desync, incomplete match or changed
world/map when rejoining. Escape cancels the desktop or Amiga run.

## Prepare the server

On Linux (openSUSE Leap 16 is the preferred platform), build the test tools:

```sh
cmake -S . -B build-endurance -DCMAKE_BUILD_TYPE=Release \
  -DOFP_BUILD_SDL2=OFF -DOFP_BUILD_TESTS=OFF
cmake --build build-endurance --parallel "$(nproc)"
python3 tools/client_endurance.py prepare "$HOME/openfp-endurance" \
  --clients 3 --minutes 1 --port 29871
./build-endurance/ofp_server -c "$HOME/openfp-endurance/server.cfg" --check
./build-endurance/ofp_server -c "$HOME/openfp-endurance/server.cfg"
```

Keep this process separate from the public service. The generated configuration
disables public listing, statistics/replay uploads and persistent player data.
It copies a rotation of bundled maps and waits for all three test clients before
starting; bots fill the remaining places, within the map's capacity. Allow the
chosen UDP port between the test machines. A different existing directory is
required for a new configuration so a previous run is not overwritten.

`--clients` accepts 2–8 actual clients. The default rotation for three clients
uses four-player maps; two clients also exercise a Classic map. Use repeated
`--map /path/to/map.ofpmap` arguments for a specific rotation. Each map must have
room for every client. More than four clients default to a generated huge map.

## Start the clients together

Build clients using [BUILDING.md](BUILDING.md). Run each command from the game
directory, replacing `SERVER-IP` with the private server's reachable address.
Use the same cycle count on every client; 300 one-minute matches are an overnight
run of roughly five hours plus loading/reconnect time. This is a cycle count,
not a wall-clock deadline. Start with 2 cycles before a long run.

macOS or Linux desktop:

```sh
OFP_ENDURANCE_REPORT="$HOME/macos-endurance.csv" \
  ./openfirepower --stability-test SERVER-IP 29871 300 --name MacStress
```

For a macOS app bundle, invoke its executable inside `Contents/MacOS` instead.
On Linux, change the report filename and player name to identify that client.

Windows, in PowerShell:

```powershell
$env:OFP_ENDURANCE_REPORT = "$PWD\windows-endurance.csv"
.\openfirepower.exe --stability-test SERVER-IP 29871 300 --name WindowsStress
```

Use the executable name in your build; a CMake build produces
`openfirepower.exe`. A packaged build may use a different application filename.

AmigaOS, in the game drawer:

```text
OpenFirePowerOnline --stability-test SERVER-IP 29871 300
```

The Amiga writes `stability.csv` next to the executable. Copy it out after the
run. Its normal network stack must be available. These private test identities
do not need cloud accounts. If you add a server password, set
`OFP_TEST_SERVER_PASSWORD` in each client's environment; keep it out of commands
saved in shared logs. Report files are overwritten at startup, so use a separate
filename or drawer for each run.

For a headless diagnostic peer, `ofp_endurance SERVER-IP 29871 2 report.csv NAME`
uses the same checks. It cannot replace a real Windows or Amiga client when
validating those platforms.

## Compare results

Collect every CSV from clients that ran concurrently:

```sh
python3 tools/client_endurance.py report macos-endurance.csv \
  windows-endurance.csv amiga-endurance.csv \
  --require-platforms macos windows amigaos --min-cycles 300 > report.json
```

A successful report requires complete reconnect cycles, matching world/map
setups, shared matches and equal checksums at shared ticks. It rejects missing
platforms and incomplete files. Exit status is nonzero on failure. Keep each
process's exit status and console output as well: a crash may leave a partial CSV.

Desktop memory is resident KiB; the second memory column counts SDL allocations
(zero when tracking is unavailable). Amiga columns are free Chip and Fast RAM
in bytes. The comparison warns about persistent growth/loss after warmup. These
samples help locate problems; a short successful run does not prove that the
clients are leak-free. CSVs exclude player names, passwords, authentication keys
and chat contents. Test names appear in console/server logs.

The test uses the normal renderer and audio but scripted network inputs. It does
not replace manual controller, profile-login, results-button or display checks.
Before release, run the mixed-platform test on actual target systems and inspect
the memory trend across the full duration.
