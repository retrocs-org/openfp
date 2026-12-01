# Map fairness diagnostics

The editors' **Validate map** report shows routes and objective distances for
both teams. For a larger interactive view, build `ofp_match` and export a
standalone HTML report:

```sh
python3 tools/map_fairness.py --engine build/ofp_match \
  --map data/maps/ctf-deep-jungle.ofpmap --out fairness.html
```

Repeat `--map` to compare several maps. To use an AI tournament's exact
snapshotted maps and saved replays:

```sh
python3 tools/map_fairness.py --engine build-ai/ofp_match \
  --results /path/to/tournament-results --out fairness.html
```

The report needs no server, external scripts or network access. Select a map,
toggle routes and possible bottlenecks, or choose all deaths / deaths within
10 live seconds. Hover over a tile for its counts. The route table compares
the camp and fortress sides; blue/orange/white identify each side/shared
routes, dotted routes require destruction, purple marks possible narrow route
tiles and red marks observed deaths.

Distances are four-direction tile steps from every garage exit to its team's
other garages and the mode's objective approaches, using the validator's tank
clearance checks. Each row identifies its source garage/spawn.
**B** identifies a route that needs a destructible obstacle breached. These
are reference routes. Arena maps check every spawn against the others and
show connectivity rather than paired objective distances. A difference above 25%
is a review hint, not a statistical verdict. Tank speed, destruction time,
fuel, turret exposure and opponents are not represented in the distance.

Possible bottlenecks are route tiles with at most two open orthogonal
neighbours; straight corridors can be marked too. Inspect the terrain and
actual matches before changing it.

For tournament imports, death hotspots are drawn from completed rows with saved
replays. A replay's embedded map must match the selected snapshot byte for
byte, and its simulation must pass the recorded checksums. Snapshot hashes
are checked before analysis. Mismatched/missing samples are skipped with a
visible warning. Player names and credentials are not included in the report.
Only games with saved replays contribute, so a tournament that records just
its first few matches gives a partial sample. The event index is capped at
2,048 events per replay and warns if truncated. Early deaths mean fewer than
or equal to 10 live seconds since spawn; they can have several causes and do
not by themselves establish spawn camping. Inspect the corresponding replay
and the tournament's paired win results together.

For machine-readable output on one map:

```sh
build/ofp_match fairness data/maps/ctf-deep-jungle.ofpmap
build/ofp_match fairness data/maps/ctf-deep-jungle.ofpmap --replay match.ofprep
```

The JSON includes route/blocked grids, objective metrics, validation issues
and optional verified death positions. This is a diagnostic tool; it does not
change maps, gameplay, replay formats or the network protocol.

## Quick editor batches

The editor's **Bot Playtest** runs 20 or 40 matches against a fixed draft
snapshot and exports this same interactive report. It records aggregate death
positions directly from its simulation; saved replays are not required for
these batches. The report includes side wins/draws, early deaths, stationary
movement episodes, captures and objective control ticks. Paired games share a
seed and swap rosters. Default matches last at most 90 simulated seconds with
normal AI and unlimited lives. On AmigaOS, bounded normal AI uses 256 route
nodes per bot tick; compare those batches separately from desktop runs.

For the same runner without the editor:

```sh
build/ofp_match playtest data/maps/ctf-deep-jungle.ofpmap \
  --pairs 10 --seconds 90 --out new-playtest.html
```

`--pairs` accepts 1–25 and `--seconds` 1–300. The output must be a new file.
Custom maps use their saved mode; older maps
use the first advertised mode, falling back to Conquest for maps with points,
Team Deathmatch for arenas or Capture the Flag otherwise. Paired batches
require a team mode; Annihilation and Warlord are rejected.
The report contains the exact snapshot hash and source-specific route metrics.
Cancelled editor runs may be exported: wins and objective totals cover only
completed matches; deaths and stationary episodes can include the unfinished
match. Stationary episodes mean eight seconds of commanded movement without
advancing one tile, counted once until movement or input resets the episode.
Hotspot cells saturate at 65,535 events. These short synthetic batches are
review hints; inspect the map and run a larger tournament before claiming
balance or an AI improvement.


## Comparing saved editor versions

From the editor bot panel, use **Heatmaps / Compare** to keep a completed run
of a saved map as Baseline A. Edit and save B, run the same number of matches,
then export the comparison. It contains both immutable snapshot hashes and
uses the same fixed seed schedule, team rosters, AI profile, duration and
match count. Cancelled, unfinished or incompatible runs cannot be compared.
Use the map selector to switch A/B; the report shows the camp win-count change
alongside both sides' results. No statistical significance is implied.

Death, early-death and stationary-episode heatmaps can also be shown directly
in the editor. They hide when the edited map no longer matches the selected
snapshot, and can reappear after an undo restores the exact draft. Stationary
locations are counted at the eighth second of an episode. Their cell counts,
like deaths, saturate at 65,535. Exported reports retain both snapshots' route
and hotspot diagnostics independently of subsequent editing.
