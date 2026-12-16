# Technical notes

The detailed notes that used to be the README. For the overview, see the [README](../README.md); to set up, see [INSTALL.md](INSTALL.md).

The village is made of NPC farmers. Each file in `assets/personas` spawns one
villager on a new game, with a name, persona, money, seeds and a character model;
the village layout gives each villager a house and a fenced farm plot. Each NPC keeps
a short job queue that a rule-based planner refills by time of day: sleep at home
(21:00-06:00), farm work on its own plot (water,
harvest, clear, plant, till), carrying crops to the barn, resting at home when there
is nothing to do, and chatting at the plaza in the evening (19:00-21:00). NPCs walk
along A* routes on the tile grid (`src/environment/Pathfinding.h`). See [one farmer: persona and proposed job tools](npc-jobs.md)
for the job priorities and the planned language-model tool contract.

The game starts in first-person play with a minimal HUD. **F1** opens the dockable
editor and switches back. In the editor, hold **right mouse** in Scene View to fly,
or toggle capture with **F3**. The Inspector shows each villager's job queue.

See the [editor extension guide](editor-guide.md) for controls, the frame-flow
diagram, panel registration, inspectors, selection, gizmos, and examples of adding
your own UI. **View > Reset workspace** restores the default layout.

Click **Paint farm** in Scene View to add soil with the mouse; select **Erase**
(or hold Shift) to remove it. Use **Scene > Save World / Load World**
to preserve it and the current world state. The default save is `saves/world.json`
when launched from `build`, and the game loads it at start whenever it exists (an Esc menu
saved game, `saves/game-save.json`, then loads on top of it). See the [persistence and agent API guide](world-persistence.md)
for live observations, saved-world queries and extension examples.

A single game clock (`src/engine/GameClock.h`, owned by the Scene) keeps the
world's time of day: by default one game day lasts 20 real minutes and a new
game starts on Day 1 at 06:00. Crop growth, watering and withering are measured
in game hours (a growth stage takes 6 hours, a watering lasts about 8, and dry
seeds wither after 12). The play HUD shows the time top-right; the editor's
**World** inspector can pause the clock, change the day length or set the hour.
The clock is saved with the world.

The starter village is laid out by rule from `assets/world/village.json`: paths,
plaza, farmsteads, landmarks, a pond, gentle hills toward the map edges, and nature
props (forest, road trees, orchard, meadows, rocks) scattered with a fixed seed inside
named zones that keep clear of paths, plots and buildings. Buildings, fences and tree
trunks block the tiles they stand on. All downloaded models are CC0; see the
`LICENSE.txt` in `assets/buildings/quaternius` and `assets/nature/quaternius`.

The player and villagers collide with solid shapes and slide along them: boxes for
buildings and fence segments, circles for tree trunks, rocks, barrels and crates
(`src/environment/Colliders.h`). The sun casts soft shadows from a shadow map that
follows the camera; light comes from the sun plus a sky/ground ambient, with a light
haze toward the horizon. Trees and bushes sway in the wind (`"sway"` per model in
`village.json`). Ponds are real basins in the terrain with a rippling water surface.
The editor's **World > Shadows and atmosphere** section toggles shadows and sets their
resolution, distance and the haze.

Farmers sell crops and buy seeds at the plaza market stalls, at fixed prices from
`assets/world/market.json`; crops kept in the barn are saved with the world. In play,
walk up to Godric the merchant and press E to trade crops and seeds (planting uses a seed). East of the
plaza, the tavern has an outdoor garden; its keeper (`npc_tavern_keeper.json`) opens at
10:00 and closes at 23:00. In the evening each farmer goes to the plaza, the tavern or
home, by their persona's `"leisure"` favourite. See
[Market and tavern](market-and-tavern.md).

Crops are low-poly models (CC0 Quaternius corn and a leafy plant, see
`assets/nature/quaternius/LICENSE.txt`): four plants per tile, each turned, sized and
leaned by a per-tile seed, from seedling through young corn to ripe corn with cobs, and
brown drooping stalks when withered. They sway in the wind and cast shadows
(`src/environment/CropVisuals.cpp`); the growth rules in `Farm` are unchanged.

Use **Map labels & navigation** to click-place named locations, paint Blocked
tiles, or assign traversal costs (paths 0.5, grass 1, farm soil counts 1.5x). Labels, centers and
tile costs are saved with the world and available through the agent query API.

See [the model, animation, and camera diagram](model-animation.md) for the
Vendor runtime and game-specific adapter responsibilities.

Character models load shared FBX animations automatically. See
[Adding animations](../assets/fbx/people_unity/animations/README.md) for the drop-in
folder, NPC preview controls, and state filenames.

Build on Windows with Visual Studio 2022 **Desktop development with C++**,
the MSVC v143 x86/x64 tools, a Windows 10 or 11 SDK, and CMake on `PATH`.
From the repository root, create `build` if it doesn't already exist, then run:

```powershell
cd build
cmake ..
cmake --build .
```

Run `.\bin\Debug\HEARTH-AND-HARVEST.exe` from `build` so the asset and shader
paths resolve. The Debug build is for working on the code and runs several
times slower; to play, build and run Release:

```powershell
cmake --build . --config Release
.\bin\Release\HEARTH-AND-HARVEST.exe
```

To share the game, run `powershell -ExecutionPolicy Bypass -File tools\package.ps1`
from the repository root. It builds Release and puts everything a player needs (game,
DLLs, MSVC runtime, assets, shaders, models, model server) in `dist\HearthAndHarvest`
and `dist\HearthAndHarvest.zip`. Players unzip it and run `game\HEARTH-AND-HARVEST.exe`.

A fresh Visual Studio build selects Win32 to match the bundled
libraries. If reusing a directory previously configured for x64, run
`cmake --fresh ..` once (CMake 3.24+), then build normally.
