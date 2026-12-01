# Maps

A game is played either on a freshly generated battlefield ("RANDOM") or on a
map file. Each map file also sets the battle's **time of day** (day, dusk or
night). For a random battlefield you pick it on the game-type screen. On the game-type screen, pick the **WORLD** (classic, desert,
jungle, winter), then the **MAP**: RANDOM, or one of that world's map files.
A picture beside the menu shows the map with both camps and flags. For
RANDOM it shows the very battlefield you'll get.

## Where maps come from

| Folder | What | In git |
|---|---|---|
| `data/maps/` | maps that come with the game | yes |
| `data/maps/original/` | made from **your own** Fire Power disk by `tools/ofp_maps.py` | no |
| `…/OpenFirePower/maps/` (next to `settings.ini`) | yours, saved by the map editor | — |

## Classic world and disk imports

The Classic world comes with four new 1 vs 1 maps in the 1987 style:
Dust Crossing, Perimeter Road, Switchback and Twin Boulevards. They use
continuous two-tile roads linking two walled bases. Each base has one garage
and a destructible building that conceals its flag. Four-tile gates open
for their own team. Opponents can destroy a gate to breach the wall.

The ADF import tools remain available separately.

**With the tools** (also brings the disk's graphics and sounds):

```
python3 tools/ofp_adf.py theme FirePower.adf     # graphics, sounds and the maps
python3 tools/ofp_maps.py FirePower.adf          # just the maps
```

Disk imports are separate from the four authored Classic world levels.

This reads the maps on your disk and writes them as `.ofpmap` files. Identical
maps (several levels share one) are written once; a typical disk gives six.

**Size:** an original map is 64 × 64 blocks of 64 pixels. Each block becomes
2 × 2 of our 16-pixel tiles, so the maps keep their layout at half the
original's scale.

**Ground:** original street blocks supply the road shapes. Walls, landing
pads and rubble are classified separately. The two sizes of tree remain
canopy.

**Buildings and guns:** mapped by block number to remake structures, at their
imported positions where the footprints fit. First-aid pads belong to the
nearer garage's team.

**Home bases:** the original player's garage (block 20) anchors the first
spawn. The importer adds one garage at least 60 tiles away for the second
side, favoring clear ground with a road outside the door. These maps use
`bases=garages` and keep the surrounding terrain and structures instead of
generating full compounds. Each side's flag is outside its garage.

## Desert island maps

**Saltwater Pass** (medium) and **Twin Harbors** (large) support Capture the Flag
and Conquest. Both maps have multiple paved crossings between islands.

## The map editor

On macOS, move two fingers over the editor canvas to pan horizontally or vertically.
Pinch out to zoom in or pinch in to zoom out around the pointer.

Choose **Map Editor** to start a blank Large map in the Classic world. To edit an
existing map, press Escape and choose **File > Open**.

The sidebar groups tools into Ground, Roads, Nature, and Base, with thumbnails
from the current world’s artwork. Press Tab or
use the category arrows to switch lists, then scroll to see more tools.
Use **Map** to open the overview and click a tile, or move the marker and
press Fire, to jump there.

| Action | macOS | AmigaOS |
|---|---|---|
| Choose a category | Tab | Tab |
| Choose a tool | Q and E | F3 and F4 |
| Open the overview | F6 | F7 |
| Move or paint | Player 1 movement and Fire | Player 1 movement and Fire |
| Pan or erase | Right-drag to pan, right-click to erase | Same |
| Editor menu | Escape or controller Start | Escape or Player 1 Mine |
| Undo / redo | U / R, or Editing Tools | F9 / F10, or Editing Tools |

Use **Options** to set the world, weather, time, soundtrack, size, game mode, and
player count. Small supports 2 players, Medium 2 or 4, Large 4 or 6, and
Huge 8. A new Large map defaults to 4 players. Resizing preserves existing
positions, metadata, buildings and team areas, anchored at the top left.
Expansion adds bare ground and moves the outer border. Before shrinking, a
crop preview counts affected terrain, buildings, garages, objectives, spawns
and team areas. Partly cropped buildings are removed as whole objects after
confirmation. Generated bases and team areas that would disappear must be
moved inside the proposed size first. A size change can require a different
player count; adjust garages before saving/testing. Undo restores the previous
size and contents. World, weather, and time changes preserve the layout.
Choosing an enhanced world while the draft uses Classic rules switches it to
Capture the Flag. The Classic world and Classic rules both disable weather.
The toolbar's **Time** and **Weather** buttons control the editor previews.
The saved map keeps the settings from **Options**.
**Soundtrack** chooses among the tracks available for that world. Winter offers
Cold Grounds and Through the Snow; Wasteland offers Space Graveyard and Cannon
Tube. Changing worlds resets this choice to the new world's default. Music
choices survive saving, sharing, network play and replay playback.

Open **Set Area**, select **Team 1** or **Team 2**, and drag on the overview
to draw an area. Drag inside a rectangle to move it or drag an edge or corner
to resize it. The editors assign buildings and guns to the team that contains
their footprint. Guns outside both areas are hostile to both teams.
Each garage and its exit must fit inside its team's area. Place one garage
per player, split evenly. Flag bases are available in Classic and Capture the
Flag. An imported map with built-in bases keeps its existing area layout.

Use **Details** to enter a title, description, author and optional contact.
**File > Save** stores these fields in the map. **Network > Upload Map to
Gallery** makes them public.

### The AmigaOS editor

The AmigaOS editor has the same tools as the desktop one, sized to its screen:
**Test Run** (your side, bots with you and against you, their level; a slow
machine still tests with one idle tank), **Random Map** (seed, amounts,
symmetry, shores), **Fill Area** (Draw Shapes), **Turret Coverage** and
**Changes Since a Version** (Canvas View), **Options > Bridges**, the water and
bridge tools, Path and Smooth (fixed sizes: Shore rings 3 x 3 of deep water two
tiles wide, Smooth works two tiles round the cursor), the playtest's guns-on-
routes line and prefabs with their triggers. **Triggers** lists the zones and
triggers as their map-file lines (see Scripted events): Fire edits a line as
text (Enter reads it back, Escape cancels), Del removes one, and the last rows
add a trigger or a 5 x 5 zone at the cursor. Its menus scroll past nine rows.
It has no command palette.

### Test runs

**Test & Validate** in the editor menu plays the draft: **Test From the Start**
(F9) or **Test From the Cursor** (F10, your tank placed at the cursor when the
ground there is open). Choose **Play As** camp or fortress, **Bots With You**,
**Bots Against You** and the **Bot Level**; the counts are fitted to the
garages or spawn points the map has, and the choices last until the game
closes. The default is you on the camp against one normal bot. Leaving the test
returns to the editor where you were. **Validate Map** (F7) is in this menu too.

### Random maps

**File > Random Map** starts from a generated battlefield of the map's size.
**Generate New Map** (G) uses a new seed. **Seed** shows the current one:
left/right changes it and Fire builds it again, so the same seed and settings
always give the same map. **Water**, **Forest**, **Rocks**, **Roads** and
**Buildings** set how much of each, from 0% to 200% of the world's usual
amounts in steps of 25%; past 200%, Water goes round again with **+ Shores**,
a shallow shore a tile or two wide round the lakes and rivers (never in a
camp, nor in Classic or on the Moon). **Symmetry: 180 Degrees** makes each half of the
ground the other turned round, with the bases in mirrored corners; the camp's
helipads and the guns cleared away from it stay one-sided, as on every
generated map. Replacing an edited map asks first. Matches' own random
battlefields are not affected by these settings.

## Editing tools

**Go To (/ or Ctrl+K)** opens the command palette: type a few letters of any
menu row or tool ("shore", "zoom in", "options bridges") and Enter goes
there: a command runs, a setting opens its menu at that row, a tool is chosen.
Menus longer than nine rows scroll ("v MORE").

**Canvas View > Changes Since a Version** compares the map with one of its
Named Versions: pick the version (or press D in Named Versions): changed ground
is marked amber, buildings added green, removed red, changed side or kind blue,
with the counts at the top, including zones, triggers and settings. It follows
your edits until you turn it off.

Prefabs carry their scripted events: copying an area takes the zones wholly
inside it and the triggers that act only on places inside it (and those set
off by them), and saving it to the Prefab Library keeps them. Pasting the
prefab adds them as new zones and triggers, renumbered; rotating or mirroring
the clipboard turns them too. Ordinary copy, paste and move within a map leave
triggers alone.

Open **Editing Tools** from the editor menu. Undo and redo include terrain,
buildings, team areas, map options and details. Holding Fire or dragging a
terrain brush creates one undo step. History keeps at most 32 actions within
16 MiB on SDL clients and 1 MiB on AmigaOS, including its working snapshots;
older actions are dropped as needed. History is local to the open draft.

**File → Save As / Separate Copy** asks for a name and creates a fresh local
map file. It switches editing to that copy and leaves the original untouched.
Published-series and private-cloud identity sidecars are not copied. Normal
Save keeps the current map's identity. **Recent Maps** remembers the last 12
existing local files; opening one asks before discarding unsaved edits.

**Named Versions** keeps up to 32 labelled local snapshots, including unfinished
maps. The browser previews the selected version. Fire opens it as a separate,
unsaved draft; the saved source and its publication identity remain intact.
Use Save As to keep the restored draft. Versions are never overwritten
automatically: remove an unwanted entry with Right/Remove and confirmation.

**Prefab Library** keeps up to 32 named selections across maps and restarts.
Select an area or copy it first, open the library, choose Left/Save New and
enter a label (or accept the suggested name with Fire). The preview uses the
world artwork. Fire loads a prefab into Paste Preview, where transforms,
world restrictions, whole-building and team-area checks still apply. Right
removes an entry after confirmation. Prefabs and named versions live in
`maps/editor/` in the game's local preferences, or `PROGDIR:maps/editor/` on
AmigaOS. They are local editor files and are not published or cloud-synced.

**Draw Shapes → Canvas View** offers 50%, 100% and 200% zoom and an optional
tile grid. The persistent minimap marks the visible area; click it to move
the camera without painting. On SDL clients, minus/equal or Ctrl+wheel zoom,
H toggles the grid, and I picks the terrain/building under the cursor.
**Eyedropper** is also available in the Draw Shapes menu on all clients.

**Canvas View → Turret Coverage** cycles off, **Camp Tanks** and **Fortress
Tanks**: where the other side's guns and independent guns can hit a tank of that
side. Red tiles are on a gun's firing lane, where it shoots; amber tiles are in
range and sight but between lanes, where gun turrets hold fire (the original's
eight-direction rule). Mortars lob over walls and fire at any angle. More guns
make deeper colour. The overlay uses the combat rules and updates as you edit.

**Object Inspector** is available under **Editing Tools → More Tools**; F3
also opens it on SDL clients. Select a building with Fire/Enter or a click,
including a drivable garage/helipad floor tile. The side panel shows its team,
tile coordinates, footprint, durability/indestructibility and destruction
points. Turrets additionally show per-projectile damage, nominal projectiles
per minute (RPM), targeting range in world pixels, and burst/salvo size. These values
come from the combat table; actual firing also depends on aiming and targets.
**INDEP.** identifies an independent team; its turrets target both sides.

The selected footprint has a gold border. Surrounding tiles show free placement
space in green and blocked space with crosses. This halo is advisory and does
not add placement restrictions. Garage floor/exit arrows run downward in blue;
a red cross and **EXIT STOP** identify obstruction for the tank collision box,
including enemy gates. The owner's gates remain passable. This is a local,
straight-exit check; use Validate Map for routes across the whole map.

Inspection does not paint or erase, and edit shortcuts are inactive. Arrows,
dragging, zoom and the minimap still navigate; Fire selects the building at the
cursor. Mine/Escape, F3 on SDL, or the Done button returns to editing. On AmigaOS,
the mouse wheel changes inspector zoom. Both renderers mark blocked cells with
crosses and exits with arrows as well as colour.

**Copy Selection** marks the first corner; move to the opposite corner and
press Fire. On SDL clients, M marks each corner. A selection can contain up to
64 × 64 interior tiles and must include each building's whole footprint.
**Paste Preview** (V on SDL clients) draws the copied terrain and building
artwork beneath green/red placement bounds. AmigaOS uses a dithered ghost. Fire/Enter applies the entire selection; Mine or
Escape cancels it. Invalid placement leaves the map unchanged. Ownership is
assigned from the destination team areas, with garage/flag limits enforced.

Use **Transform Clipboard** for quarter/half turns and horizontal/vertical
mirrors. While previewing on SDL clients, E/right trigger rotates, Q/left
trigger or H mirrors horizontally, J mirrors vertically and R turns 180°.
F12/controller Start opens tools without committing the paste. AmigaOS uses
the menu for transforms. Rectangular buildings permit half turns and mirrors;
quarter turns require square footprints, except gates which swap orientation.
Buildings retain their canonical facing, including downward garage exits.

**More Tools** opens selection editing and **Draw Shapes**. A copied/selected
rectangle remains outlined. Cut copies it and clears its source immediately;
cancelling its paste keeps the cut, so Undo restores the source. Move keeps
the original until the destination is confirmed, then clears and pastes in one
transaction, including overlapping moves. Duplicate retains the source. Delete
removes the selection's whole buildings and terrain. Replace Terrain changes
the terrain kind at the selection's top-left corner to the chosen terrain
tool, preserving buildings. Borders, generated bases and spawn protections
still apply. Undo clears the active selection and placement preview. Move
previews retain their shape; use Duplicate for clipboard rotations/mirrors.

**Fill Area** (Draw Shapes, or F at the cursor on SDL clients) fills the ground
of one kind connected to the cursor with the selected terrain tool. It stops at
other ground, buildings, generated bases, the border and, for blocking ground,
spawn points. With Symmetry on, the region around the mirrored point is filled
too. From the menu, the area it would cover is previewed under the cursor in
green or red until Fire; the fill is one undo step.

For line/rectangle tools, press Fire at the first point/corner, move, then
press Fire at the end/opposite corner. Circle uses a centre and a rim, with
radius measured by the larger horizontal/vertical offset. Rectangle and Circle
draw outlines; Filled Rectangle and Filled Circle include their interiors. All
use the terrain and brush selected when armed. A green/red preview shows
whether the complete shape can be placed. Mine/Escape cancels; buildings and
protected starts are preserved. The completed shape, including its reflected
partner, is one undo step. SDL shortcuts: Ctrl+1/2/3 arms line/rectangle/circle;
Ctrl+X/M/D cuts/moves/duplicates the selected area.

**Symmetry** cycles off, left/right, top/bottom and 180° symmetry for terrain
and building placement. Both placements must succeed together. Buildings get
the ownership of the area in which each reflected footprint lands.
**Starter Layouts** offers Capture the Flag, Conquest and Team Deathmatch
layouts at the current size and supported player count. Confirm replacement;
Undo restores the previous layout. Team areas, garages and required objectives
are included. Add cover, alternate routes and scenery before judging balance.

## Playability routes

Run the editor's **Validate Map** action (Test & Validate, or F7) to inspect its playability report. Select
an issue and choose **Jump** to focus its location. **Routes on/off** toggles the
route overlay; left/right also toggles it while the report is open. The overlay
remains visible on the editable map after closing the report or jumping to an
issue. Team colours mark reachable routes, white marks shared routes, and a
white outline marks the selected issue. These checks use the game's tank
clearance rules; a route is not a guarantee of a balanced match.

Both editors discard the overlay when the map changes and automatically check
the new draft in small work slices. A checking message appears until the fresh
result is ready. Crosses mark issue locations; the selected issue has a white
outline. Editing can continue while validation runs.

The report also lists objective route lengths in tile steps; **B** means a
route needs a destructible obstacle breached. Every garage exit is checked
against its teammates and the mode's objectives; arenas check every spawn
against the others. Objective metrics identify their source garage/spawn.
Use the standalone
[map fairness report](FAIRNESS.md) to compare both teams, inspect possible
bottlenecks and add death hotspots from matching tournament replays.

## Short bot playtests

The playtest panel (and Validate Map) also weighs each side's routes against
the guns and the water: how many tiles of the camp's and the fortress's routes
the other side's guns fire on ("UNDER FIRE: FORTRESS ROUTES 34 TILES VS 12" when
one side has it at least twice as bad), and the fords and bridges on them.

Choose **Bot Playtest** in the editor menu for 20 or 40 short matches. Each
pair uses the same seed with the player rosters swapped between sides, normal
AI, unlimited lives and a 90-second match limit. It uses an immutable snapshot,
so later edits do not change a running test. You can keep editing, return to
the progress panel or cancel. Opening another map or leaving the editor ends
the test. Fix structural/start-route errors before testing. Paired tests
require a team mode; Annihilation and Warlord use individual winners and are not supported.

The panel reports side wins/draws, deaths within ten live seconds, objective
captures and stationary movement episodes. Its balance line gives a verdict:
**Even** when the camp's share of the decided matches is within what chance
explains for that many matches (a 95% margin), otherwise which side is
favoured; fewer than ten decided matches are too few to say. The line below
compares the validation's route lengths for the two sides. Export the standalone interactive
fairness report for route comparisons and death hotspots. SDL clients save
map/JSON/HTML files under the user maps folder's `playtests/` directory and
open the HTML in a browser. AmigaOS exports HTML to `PROGDIR:maps/playtests/`;
copy it to a modern browser to inspect it. Amiga tests use bounded normal AI
(256 route nodes per bot tick) and advance slowly alongside the editor.

These are quick diagnostics, not an overnight tournament or automatic AI
training. Stationary episodes are movement commands without a tile's progress
for eight seconds; they do not prove a bot is stuck. Cancelled runs keep
partial diagnostics and clearly distinguish completed-match win totals.
Open **Heatmaps / Compare** in the bot panel to overlay deaths, early deaths
or stationary episodes on the editable map. Counts appear on desktop hotspot
cells (`++` means 100 or more); AmigaOS uses coloured markers. The overlay hides as soon as the map
snapshot changes, including during a stroke. Undo can restore a matching
snapshot. Counts describe observations, not confirmed spawn camping or stuck
bots.

To compare saved versions: save and test version A, keep its completed run as
**Baseline A**, then edit, save and test version B with the same batch size.
The panel compares side wins/draws and early deaths; export an A/B report to
switch between their routes and hotspot maps. Comparison requires completed,
uncancelled runs with the same mode, player roster, duration and fixed seeds.
It remains a short diagnostic sample. Baseline A survives opening another map
within the editor and is cleared when leaving it. The latest current run is
replaced by a new run; export reports you want to keep.
See [fairness diagnostics](FAIRNESS.md) for the CLI and report details.

## River brush

In the SDL editor, choose **River** under Ground, or search for it with `/`.
Click or press Fire to place waypoints. The preview includes the stretch to
the cursor. Use **1–5**, the mouse wheel, or the controller shoulder buttons
to set the width. Press **B** on the keyboard or **X** on the controller to
toggle shallow banks in worlds that support them. Press **M** over a waypoint
to move it, then click or press Fire to place it again. Backspace removes the
last point. Enter or Start commits the preview in one undo step. Escape or
the controller's back button cancels it. The brush respects symmetry and
rejects routes through bridges, walls, buildings, protected camp ground or
spawns. It detects connected stretches of road within the stream as separate
crossings. Press **C** (right-stick click) to select a crossing and **T**
(controller **Y**) to switch it between bridge, ford, and gap. Bridges are
the default where supported. Classic rules use gaps. The preview shows the
crossing tiles before you apply the whole river.

Press **P** while drafting to cycle the default for crossings without a
manual override. Changes to the default leave individual choices intact.

When a preview includes a gap, the editor compares routes from starts to
objectives before and after the planned edit. If any routes disappear, the
preview names the first affected start and objective and marks a gap in red
when making it passable would restore a lost route. Some routes can require
several crossings to be fixed together, so the warning can appear without a
single red gap. Enter or Start acknowledges a warning, and a second press
applies the river.

## Terrain-only selections and area restore

In the SDL editor, choose **Terrain Only** in Selection Tools or search for it
with `/`. Select an area as usual, then copy, move, or replace its terrain.
Building footprints, generated camps, and arena spawns are protected. A paste
skips protected destination tiles. A move that would cover one is refused
before any terrain changes. Replace fills the editable ground with the
selected terrain tool. Trigger zones stay in place.

To restore part of a named version, open **Named Versions**, highlight the
version and press **D** to compare it. Select the rectangle on the canvas
and choose **Restore Version Area**. The command restores terrain and changed
whole buildings in that rectangle in one undo step. Expand the rectangle if
it cuts through a changed building. Starts, garages, flags, scripts, zones,
and map-wide settings stay with the current draft.

### Selection layer locks

**Selection Tools** has separate locks for ground, buildings, and zones.
Zones are locked by default. Unlock zones to copy, move, or restore whole
zones. The canvas lists the trigger numbers that reference the selection’s
zones. Moving a zone keeps its ID and references. Copying allocates a new ID.
Deleting a referenced zone is refused. When ground is locked, moving a
building changes only its old and new footprints.

Area restore applies only to unlocked layers. A zone restore keeps the saved
zone ID. Select both the current and saved rectangles if a zone moved.
Restores that would remove a zone still used by a trigger are refused.

### Spawn reachability overlay

Put the cursor on a garage or an arena spawn and run **Spawn Reachability**
under Canvas View or from the command palette. Green marks tiles reachable
from that start. Amber marks tiles reachable only by breaching destructible
terrain or buildings. Friendly gates count as open without a breach. Escape
hides the overlay, and map edits clear it.

## Bridge-out route preview

Place the cursor on an intact deck and run **Bridge Out at Cursor** from
Test & Validate or the command palette. The report compares routes before
and after removing the connected deck. It lists the affected start and
objective, distinguishes lost routes from routes that now require a breach,
and shows whether each side can reach a repair position. Enter or Fire jumps
to the selected route’s start. The simulation runs on a copy of the map.

## Path, Bridge Template and Scatter

- **Path** in Roads places editable waypoints. Click or press Fire to add a
  point. Drag an existing waypoint to move it, or press **M** over it, move
  the cursor and press Fire. Backspace removes the last point. **1–5** sets
  the width, and Enter or Start commits the preview in one undo step.
  Paths bridge deep water and keep existing fords.
- **Bridge Template** in Roads spans a straight stretch of deep water.
  Drag from one dry bank to the other, or choose each bank with Fire.
  Use **1** or **2** for the deck width. The second lane extends east
  for a north–south crossing and south for an east–west crossing.
  **B** or controller **X** toggles intact and wrecked decks.
  **T** or controller **Y** toggles a road tile at each end of each lane.
- **Scatter** in Nature stamps or paints trees, rocks, or rubble on open
  ground. **M** cycles the material, **B** cycles density from 20% to 100%,
  and **T** changes spacing from one to three tiles. On a controller these
  are Right Stick, **X**, and **Y**. Use **1–5** or the mouse wheel to change
  the brush radius. The preview uses a fixed pattern, respects symmetry
  and leaves roads, buildings and spawns in place. Undo removes one stroke.

## Local campaigns

Choose a first map in **Local Game**, then open **Tools → Campaign**. With
Random selected, the bundled two-mission campaign starts at Desert Night.
The tactical briefing uses each map's description. Win as Camp to continue
to the next mission. A loss or draw offers a retry. Before the first
briefing, the campaign checks that every link resolves to a loadable map.
A missing or ambiguous link, an invalid filename, or a loop blocks launch.
Blank mission descriptions are counted in a warning on the briefing screen.

To chain your own maps, set **Next Mission File** in the editor’s **Details**
panel. In a map file, add `next_map=second.ofpmap` before the tile section.
Put both files in the same folder so the client can resolve the filename.
Use `description=` for the briefing text and leave `next_map` out of the
last map.

**File → Campaign Branches** lets you set destinations for wins, losses or
draws, and completed objectives. An objective branch uses a one-based trigger
number and a map filename, for example `3 rescue.ofpmap`. After a mission ends,
its objective branch takes priority if that trigger fired. Otherwise the win
or loss branch applies. Leaving the win destination blank ends the campaign
on a win. Leaving the loss destination blank retries the mission.

The equivalent map fields are `next_map=`, `next_loss=`, and
`next_objective=3 rescue.ofpmap`. Validation follows every configured branch,
allows different branches to rejoin, and flags loops, missing or ambiguous
map links, and objective branches with missing or circular trigger dependencies.

### Campaign progress

Campaigns save before the first briefing and whenever a result advances the
campaign, even if you leave from the results screen. An interrupted match
resumes from its briefing. Reopen **Tools → Campaign** with the same starting
map selected to continue or replay a completed mission from that run’s route.
Replaying a completed mission leaves campaign progress unchanged. Restarting
requires confirmation and replaces that campaign’s saved route.

## Scripted events (triggers)

A map can carry up to 32 triggers: when a condition comes true, an action
happens. Open **Triggers** in the editor menu. The list shows each trigger in a
line (a **!** marks one that can't work as written; select it to see why).
**Add a Trigger** makes a new one, a message after ten seconds, and opens it.
Change each field with left/right or Fire; fields that are places on the map
say **FIRE: PICK**: move the cursor there and press Fire (Escape cancels).
Typing a message: Enter keeps it, Escape cancels. Delete removes a trigger from
the list. Every change is one undo step.

**Zones** are up to 16 rectangles that triggers watch or blast. Fire on a zone
and pick two corners on the map to draw it; Left clears it. Zones are outlined
and labelled on the map.

Conditions (**When**): a time; a side entering a zone (camp, fortress or any
tank); a building falling (the one standing on the picked tile when the match
starts); men rescued or enemy tanks destroyed by a side, at least so many; or
another trigger having fired, optionally some seconds later. **Repeat: Each
Time** fires again each time the condition comes true anew (a tank entering
again, the other trigger firing again).

Actions (**Do**): show a message to one side or both, for about four seconds;
destroy the building or the destructible ground on a tile, or everything
destructible in a zone (never the border, garages or helipads); build a
structure for a side (independent: hostile to both), which waits while a tank
or anything solid is in the way; change the weather (not in the Classic
world; only weather the world has); let a side win; end the match as a draw; or
give a side's bots an attack, defend or patrol order. Attack sends them to a
zone, then releases them to their usual objectives. Defend holds them inside
the zone while they fight. Patrol alternates between two distinct zones.
A new order replaces the previous one for that side.

Triggers run in the shared game simulation, so every player, spectator and
replay sees the same events, and the web site's replay viewer plays them too.
**Validate Map** lists problems as warnings: a missing zone, a trigger waiting
for itself or for none, no building that can fall on the tile, nothing to
destroy, a blocked building spot, weather the world doesn't have, an empty
message.

In the file, after the header and before the tiles:

```
zone=1 40 52 10 8                         # zone 1: x y width height (tiles)
zone=2 66 44 8 8
trigger=time 120 -> message camp Reinforcements are coming
trigger=enter 1 fortress repeat -> destroy 44 50
trigger=destroyed 60 20 -> build cannon fortress 70 71
trigger=rescued camp 5 -> weather storm
trigger=kills fortress 3 -> win fortress
trigger=after 2 30 -> destroy zone 1      # 30 s after trigger 2 (numbered from 1, in order)
trigger=time 20 -> attack camp 1
trigger=time 45 -> defend fortress 1
trigger=time 60 -> patrol fortress 1 2
trigger=time 900 -> draw
```

Sides are `camp`, `fortress` or `any`; `build` takes the structure names of
`struct=` lines except garages, helipads and flags. A line that can't be read
is left out, like any unknown line. Older games don't run triggers: they play by
different rules, so they can't join a server running this version.

## Editor recovery

Both editors save a dirty map every 30 seconds to three rotating recovery files.
These include unfinished maps that do not yet have all required garages.
After an interruption, reopening the editor offers **Restore Draft** or
**Discard Draft**. Restoring creates an unsaved map; manually saved maps stay
untouched. A corrupt latest draft falls back to an earlier valid generation.

Successful manual saves and an explicit exit that discards edits clear recovery
files. Desktop stores them in the user maps folder; Amiga uses `maps/` beside
its executable. Test runs, normal saves and gallery uploads still require the
usual playable-map checks. Recovery files cannot bypass those checks.

## The file format (`.ofpmap`)

Plain text, so maps are easy to share, diff and fix by hand:

```
OFPMAP 1
name=River Delta
description=Fight for the river crossings.
author=Map Maker
contact=@mapmaker
biome=jungle
base=player 7 94          top-left tile of each home base (34 x 26 tiles)
base=enemy 86 6
time=night                day, dusk or night (day when left out)
tiles                     then 128 lines of 128 characters:
....==~~^^TT,#:x          . sand  = road  ~ water  ^ rock  T bush
                          , flattened bush  # wall  : rubble  x ruins
                          I ice  o oil  O crater  w shallow water
struct=heavy enemy 40 52  one line per building or gun: type, side, x, y
end
```

* **Structure types:** `tower bunker depot barracks dome hq firstaid powcamp
  radar power warehouse helipad mg twin cannon rocket heavy mortar`
* **Sides:** `enemy`, `player`, or `independent` for a turret hostile to both sides.
* **Bases** are rebuilt from their positions when the map loads, so their
  insides aren't stored.
* **Loading is forgiving:** a building that doesn't fit is left out, and
  unknown lines are ignored.

An optional `music=` header selects a track by its stable key: `snow-theme` for
Winter or `cannon-tube` for Wasteland. Omitting it keeps the world's default.
An unknown key, or a track belonging to another world, falls back to that default.

Player-built bases use `bases=custom`, `mode=`, `players=`, and one
`compound=` rectangle per side. Their garages, flag bases and other buildings
are stored as individual `struct=` lines. The loader checks the areas, garage
counts and exits. Maps that use the earlier base formats still load.

The core reads and writes the format in memory (`mapfile_load`,
`mapfile_save` in `src/core/mapfile.c`), with no file access. That keeps it
usable unchanged on the Amiga and on the dedicated server, which sends
the map to clients as part of the match setup.


## The map's own weather and extras

Two optional lines after `time=`:

```
weather=storm            # enhanced modes: clear, thunderstorm, changing, rain, snow, snowstorm, fog, sandstorm, cloudy, eruption, or meteor
extras=pickups,hill      # or none, pickups, hill
```

A map that specifies weather uses it in the match. Winter supports Snow and Snowstorm. Winter offers Clear, Snow and Snowstorm, without rain or thunderstorms. The Graphics menu controls weather visibility on each client.

`roads=preserve` keeps painted road tiles where generated camps leave open ground.
`gates=facing` gives generated camps a paved exit toward the opposing camp when
the apron and surrounding terrain allow it. Once a forward exit opens, rear
openings close. Authored base layouts use their own gates.
Use it when laying out roads through a camp's gates or along its garage apron.

## Conquest's capture points

```
points=64,64 43,41 82,84     # up to three, in tiles
```

Without the line, conquest places them itself: the middle, and between it and each camp.

## Maps made for a mode

```
modes=flag,warlord           # flag, conquest, deathmatch, annihilation, warlord
arena=yes                    # an arena: no camps at all ...
spawns=64,22 94,34 106,64    # ... tanks come in at these (up to 8; the one furthest from the others)
```

LOCAL GAME's MAP offers the maps made for the mode chosen (and a random battlefield, which
suits it too: in the deathmatches it's an arena). A map without `modes=` has camps, so it
fits every mode but annihilation. In team deathmatch each side's spawn points are in its
own half of the arena (the camp's top left, the fortress's bottom right). The bundled ones:

* annihilation, 8 arenas: Scrapyard, Salt Pan, Ice Floe, Jungle Pit, Rust Belt,
  Crater Field, Glacier Bowl, Neon Pit
* team deathmatch and warlord, 6 arenas in halves: Close Quarters, Sandtrap, Reactor Core, Mangrove,
  Snowblind, Foundry
* conquest, 6: Crossfire, Three Rivers, Frostline, Highlands, Data Nodes, Monsoon Front
* capture the flag, 18: the camp maps, and the long ones with the camps in
  far corners (Long Haul, Border Run, Deep Jungle)

`tools/make_mode_maps.c` makes the deathmatch maps and the arenas.

## In the editor

P places a capture point at the cursor (P on one takes it away; three at most), O a spawn
point (eight at most; coloured by the half it's in, for the team modes), N makes the map an
arena (no camps; it needs two spawn points) or gives it camps again, L says which modes
it's made for (the modes= line). F1 lists every key.

## Made for so many

```
players=2                    # 1 vs 1 (4: 2 vs 2; 6: 3 vs 3). Without it: as many as fit
```

A map made for fewer than fit holds only those: FILL fills up to them, the team screen
splits them evenly, and MAP offers it only when everyone fits. The bundled ones for smaller
matches: 1 vs 1 Duel at Dawn, Two Dunes, Cold Standoff (capture the flag, camps closer),
Duel Ring (annihilation); 2 vs 2 Small Hours, Rustwater (flag), Outposts, Three Wells
(conquest), Pit Stop, Ice Box (deathmatches), Four Corners, Ember Ring (annihilation);
3 vs 3 Half Moon (deathmatches). The Classic world is 1 vs 1.

## Sizes

```
size=small                   # small 64 x 64, medium 96, large 128 (the original's), huge 192
```

Before the tiles; without it, LARGE (the original levels are LARGE too). The tiles are then that many rows of that many characters. In the map
editor, Z changes a map's size (growing: sand to the new edge; shrinking: bases that
no longer fit go to their corners); G makes a random map of its size.

## Trees overhead

`P` in the tiles: trees you drive under and hide beneath, as in the original (the original
levels' trees come in as these; `tools/add_groves.py` adds groves to map files). Shots pass
through and they stay; the computer's tanks don't see you under them unless they're close.

## Starting a map

The editor (MAIN MENU -> MAP EDITOR) opens the map chosen under LOCAL GAME's MAP for editing,
or, with MAP on RANDOM, a new empty map of LOCAL GAME's world: sand, the border and the two
bases. G (NEW RANDOM MAP) makes a random battlefield to start from instead; C (CLEAR) empties
a map again, its bases kept. Changing the world (B, or WORLD in START's menu) changes how it
looks at once.


### Enhanced surface tiles

`I` is driveable ice (Winter), `o` an oil spill (enhanced terrestrial worlds except Winter), `O` a dry, impassable crater trench (Moon Base), and `w` shallow water (every enhanced world but Moon Base; see below). `~` remains open water, unavailable on Moon Base. Ice and oil reduce braking and steering grip. Classic permits none of these new surfaces. Both editors filter their palettes by world and replace incompatible surfaces when applying a different world (shallow water becomes sand: a ford stays a way across).

### Shallow and deep water

Shallow water (`w`) is driveable but slow going: about 60% of a tank's top
speed, with half the acceleration. Shots pass over it, mines can't be laid in
it, and the computer's tanks route through it only when it saves them the
trouble. On Volcanic the same tile is a cooling lava crust: just as slow, and
still hot enough to wear a point of armour off every four seconds (never the
last one).

Deep water (`~`) sinks tanks with enhanced rules, on every map: a tank can
drive in, and once the middle of the tank is over deep water it sinks. That
loses the tank as if it were destroyed, with a splash (on Volcanic, flames)
instead of an explosion and "YOUR TANK SANK!". A flag it was carrying goes
straight home. The computer's own tanks never drive into deep water and keep
a wider berth from it. With Classic rules, and in the Classic world, deep
water stays a wall, as in the original. Lay shallow water round deep water
and the shore becomes the warning: slow ground before the deep.

Replays recorded before deep water sank tanks carry no `water_rules=1` line,
and play back with deep water as a wall, as they were recorded; a map that
says `water=sinks` (written while sinking was a per-map choice) sinks tanks in
those replays too.

### Bridges

A bridge (`H`) is a deck over deep water: tanks drive across it, and shots
fired along it fly over. A tank's shot fired across a bridge, from the side,
hits it; four hits (heavy shells, rockets and mortar bursts count double)
break that tile. Guns on the map never break bridges. A broken tile becomes a
wrecked bridge (`h`): deep water with the bridge's stumps in it, and any tank
on the tile when it falls goes down with it, whatever the map.

A tank standing still at the end of the gap, on the bank by the bridge's two
posts or on the deck where the gap starts, rebuilds the wrecked tile beside
it, one tile every three seconds ("REBUILDING THE BRIDGE: HOLD STILL"), and so
on across the gap. A map can rule that out:

```
bridges=fixed            # broken bridges stay broken: a broken tile is open water
```

Maps can start with wrecked bridges for the players to rebuild. With Classic
rules a bridge is a plain road (a causeway) and a wrecked one deep water.

### Water in the editor

In the desktop editor, the Ground tools have **Shallow** (**Crust** on
Volcanic) and the **Shore** brush, which paints deep water and rings it, and any
deep water near it, with shallow water about half the brush wide (1 to 3
tiles), turning only open ground (not rock, walls or buildings). The Roads
tools have **Bridge** and **Wrecked Bridge** (over water only) and **Path**:
Fire at the start, Fire at the end, and it lays a road that joins up four ways
(the brush wide), with bridges over deep water, fords left as they are, and
buildings and bases skipped; one undo step. The Nature tools have **Smooth**:
held over the ground it tidies natural terrain (lone tiles, ragged edges) a
little more each moment. All of them follow Symmetry. **Options > Bridges**
sets "Can be rebuilt" or "Stay broken". Shallow and deep water join without an
edge, in every world's own water colours, and bridges have posts at each end.

Validate Map warns about shallow water or bridges the world will turn to land,
broken bridges on a map where they can't be rebuilt, and deep water within a
few tiles of a garage exit, a flag base or an arena spawn.

## Browsing shared maps in the desktop client

The in-game gallery loads its list, previews and downloads in a background
HTTP worker. Moving between maps replaces an obsolete preview request; only
the latest selection can update the picture. Back/Escape cancels a pending
request immediately; press it again to leave. Retry with R or the controller's
refresh button. Completed downloads are validated on the menu thread and saved
through a temporary file. Existing maps are given a new suffix, never replaced.

## Community map ownership and revisions

Sign in on the website and open Account → Your maps to publish a saved `.ofpmap`
file or update one of your own series. Publication runs the game's validator and
stores route/fairness diagnostics. Those diagnostics do not guarantee balance.
The latest revision appears in normal discovery; older revision IDs remain
downloadable from the map detail/history page and from saved client favourites.
Concurrent edits must refresh before publishing. Hidden latest revisions cannot
be bypassed by a creator update. Original editor uploads remain unowned and
cannot be claimed merely by matching their author name.

Privacy deletion removes creator attribution, contact metadata and revision
notes. Administrative removal and privacy cleanup remain exceptions to keeping
identical downloadable bytes forever.

## Publishing revisions from the game

On desktop and Apple TV, sign in to a cloud profile, save the map, then select
**Publish / share map** in the editor's Network menu (F8 on a keyboard). An owned
map downloaded or previously published by that client becomes a new revision;
a stale revision or another creator's map is rejected. Desktop Shift+F8 publishes
an edited copy as a new series. Repeating an unchanged publication returns its
existing owned revision. Publication uses HTTPS in a cancellable background job.
Local profiles retain anonymous sharing to their configured gallery; cloud
publication uses the official gallery. Escape or the controller Back button cancels the local request; a server may already have accepted it, so check
Account → Your maps if confirmation is lost.

The gallery shows revision and verified creator information. Older saved
favourites remain pinned. U on a keyboard or the right-stick button downloads
an available newer revision separately. Maps already on disk are not replaced.
An `.origin` sidecar scopes series/revision tracking to its gallery service;
keep it with the map. Older servers retain their original gallery format.

AmigaOS F8 publishes owned revisions through AmiSSL when the selected profile
has a cloud session. Local profiles retain legacy anonymous sharing. My Map's
origin follows its backup when a new map replaces that file. Publication occurs
in a separate worker; leaving the editor cancels local result handling.
