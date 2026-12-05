# World saving, map editing and agent access

## Use it in the editor

1. Click **Paint farm** in the Scene View toolbar (or select Farm and enable
   **Edit with mouse** in its Inspector).
2. Choose **Add farmland**, then click or drag on the ground. The hovered tile
   is highlighted green. Existing crops are left intact by the add brush.
3. Choose **Erase**, or hold **Shift**, to remove tiles. The highlight turns red;
   erased soil and crops become grass. Disconnected patches and gaps are supported.
4. Click **Done** or press **Escape** to stop painting. Right mouse still lets
   you fly the camera; it does not paint.
5. Choose **Scene > Save World**. The default path is `../saves/world.json`.
6. Use **Scene > Load World** to restore it. Type another filename into the Scene
   menu to keep multiple worlds.

When launched from `build` or `src`, the default is the repository's `saves`
folder, which is git-ignored. Saving creates the directory. Paths are relative
to the working directory, as with the game's existing asset paths.

Saves are explicit: closing the game does not save automatically, and startup
still opens the default world. Load pauses editor simulation and resets NPC
behavior to Idle. Load World restores the last saved world. F1/Play still uses
the current scene.

Painting pauses simulation. Changes are applied to tiles directly. A small
terrain-density texture hides/reveals existing grass, and flower clumps switch
visibility. Painting does not regenerate grass, replace its buffers or reload
flower models. The tile type is the source of truth for farming, queries and saving,
so no separate area/rectangle list needs to stay in sync.

### Labels and navigation tiles

1. Click **Map labels & navigation** in Scene View or the Hierarchy.
2. In the Inspector, type a **Name** (for example, `Village X`), click
   **Place new label**, then click the ground to choose its center.
3. Select a label in the list or click its on-map text. Use **Rename**,
   **Move with mouse**, **Center X/Z**, or **Delete**. **Focus** frames its center.
   Renaming/moving keeps its stable ID. Escape cancels placement.
4. Under **Navigation tiles**, choose **Blocked**, **Unblock to grass**, or
   **Traversal cost**, then click/drag tiles. Hovering shows the tile's current
   cost and walkability. **Done** or Escape stops painting.
5. **Scene > Save World** saves everything together.

Labels are named points, with `id`, `name` and world-space `center: [x, 0, z]`.
They do not claim tiles or define region boundaries. Names may repeat; IDs are
unique and survive save/load. Names support UTF-8, up to 128 bytes; centers must
be on the ground inside the map. There can be up to 4096 labels.

Each tile has `traversalCost` (finite, 1–1000; default 1). It is a persistent
terrain cost multiplier, not an A* search's temporary `g`, `h`, or `f` score.
Blocked tiles are never walkable, regardless of cost. Blocking replaces soil and
crops with dark ground; unblocking restores grass, not the previous crop. Farm
brushes do not override Blocked tiles. Painting cost changes only the cost.

The current NPC stops when a movement step hits a blocked tile; first-person
walking also respects blocked tiles. Editor free-roam remains unrestricted.
Movement checks the whole segment and a small body clearance, so large steps
cannot jump across blocked cells. Painting beneath an actor can trap it; unblock
the tile or reposition it with the editor. Automatic detours require a future
pathfinder; this change supplies its data and queries, not a full A* implementation.

## What is stored

| Section | Data |
| --- | --- |
| Header | Format identifier, version, stable world ID |
| Farm | Grid size, tile size, full row-major tile data (including all painted patches) |
| Tile | Type, traversal cost, color, visibility flag, grass density and complete crop state |
| Labels | Stable ID, name and world-space center for each named place |
| Crop | Stage, growth timer, water level, watering timer and growth/wither/decay settings |
| Foliage | Grass/flower seeds, density, patch settings, generator version |
| NPC | Stable ID/model ID, position, yaw, uniform scale, speed and target |
| Player | Stable ID, feet position and look angles |
| Environment | Simulation time and lighting |

GPU handles, meshes, textures, console messages, editor camera/selection, preview
animation, velocities and in-progress NPC actions are not saved. Terrain,
collision bounds, crops and foliage are rebuilt. A load is a world-state restore,
not an exact mid-frame physics or NPC-action checkpoint. It does not simulate
time spent outside the game.

`Tile.visible` is preserved as data; the current terrain renderer does not yet
use it to hide tiles. This change does not add terrain visibility behavior.

## Small, separate responsibilities

```mermaid
flowchart LR
    UI[Editor Save / Load] --> Scene[Scene commands]
    Scene <--> Adapter[ScenePersistence]
    Adapter <--> Data[WorldSnapshot]
    Scene --> Store[WorldStore]
    Store <--> Serializer[WorldSerializer]
    Serializer <--> Data
    Store <--> File[Versioned JSON file]
    Data --> Query[WorldQuery]
    Query --> Agent[Future agents and tools]
```

| Location | Responsibility |
| --- | --- |
| `src/environment/Tile.h`, `FarmState.h` | Shared plain tile/crop/farm data |
| `MapLabel.h`, `GridNavigation.h` | Plain label data/validation and shared blocked-cell movement checks |
| `src/persistence/WorldSnapshot.h` | Plain world data and operation results |
| `WorldSerializer.*` | JSON conversion, defaults and validation |
| `WorldStore.*` | Bounded file reads, temporary-file save and backup |
| `ScenePersistence.*` | Capture live state; prepare resources and restore it |
| `WorldQuery.*` | Immutable tile/entity/label observations and navigation queries |
| `src/editor/MapTools.*` | Label inspector, placement and map markers |
| `Scene::PaintFarmTile` / `Farm::PaintTile` | Add/erase a tile; mark crops and foliage for refresh |

The `WorldData` CMake library contains serialization, disk storage and queries.
It links no OpenGL, ImGui, Assimp or live game objects. `GameRuntime` provides the
scene adapter. There is no registry/reflection system or network server.

## API: observe the running world

Call this on the scene/update thread:

```cpp
#include "scene/Scene.h"

auto observation = scene.ObserveWorld();
auto tile = observation.GetTile(14, 14);
auto underPlayer = observation.GetTileAt(
    observation.Player().position.x, observation.Player().position.z);
auto npc = observation.FindNPC(scene.npcId);
auto harvestable = observation.FindTiles(TileType::Grown, true); // farm only
```

`ObserveWorld()` captures a detached copy. Changes to Scene after capture do not
change that observation. `Snapshot()` exposes a const reference to all its data.
The returned observation can be passed by value to a worker; capture itself must
not race with updates to Scene. References into an observation live only as long
as that observation. There is no automatic refresh or subscription.

Coordinate lookups return `std::optional`: check for a value before using it.
Nearest-tile distances use horizontal X/Z distance in world units; ties resolve
in row-major order. Positive terrain edges use the same clamping as Terrain.
`TileObservation` contains the tile indices, world-space center, crop data,
whether it is farmland and its available farming interaction.

Example of a future agent choosing a target:

```cpp
auto observation = scene.ObserveWorld();
auto npc = observation.FindNPC(scene.npcId);
if (npc) {
    auto target = observation.FindNearestTile(
        npc->position, TileType::Grown, 20.0f, true);
    if (target) {
        // Send commands back on the scene/update thread, after rechecking the
        // live tile if the observation was processed asynchronously.
        scene.npcTarget = target->center;
        scene.SetNPCAction(NPCAction::Harvest);
    }
}
```

Queries do not mutate the world or prove a tile is reachable. Movement/pathfinding
and permission to act remain the responsibility of the future agent/controller.
The current snapshot represents the game's one NPC; additional NPC support would
extend this section to a collection of stable IDs.

### API: named destinations and pathfinding input

```cpp
auto observation = scene.ObserveWorld();
auto villages = observation.FindLabelsByName("Village X"); // exact match; may return several
if (!villages.empty()) {
    const auto& destination = villages.front();
    // Keep destination.id in an agent task; names can change later.
    auto goal = observation.GetTileAt(destination.center.x, destination.center.z);
    if (goal && goal->tile.IsWalkable()) {
        // Give goal->x / goal->z to your future pathfinder.
    }
}
auto rememberedPlace = observation.FindLabel("label_saved_id"); // optional
const auto& allPlaces = observation.Labels();

for (const auto& neighbor : observation.WalkableNeighbors(14, 14)) {
    float stepCost = observation.Snapshot().farm.tileSize * neighbor.tile.traversalCost;
    // candidateG = currentG + stepCost; keep search scores in the pathfinder.
}
bool directRoute = observation.CanTraverse({0, 0, 0}, {8, 0, 8}, .3f);
```

`IsWalkable(x,z)` returns false for Blocked or out-of-bounds tiles.
`WalkableNeighbors` returns four cardinal neighbors in north/east/south/west
order, excludes blocked cells, and returns none for an invalid/blocked source.
For this grid, Manhattan distance times `tileSize` is an admissible A* heuristic
because the minimum cost is 1. A high-cost tile is still traversable; skip
Blocked tiles instead of assigning a large finite penalty. Labels can sit on
Blocked tiles, so check the destination before planning. Label/nearest-tile
queries do not test reachability.

`CanTraverse(from,to,radius)` checks a straight X/Z segment and body clearance,
including touched corners. It rejects non-finite inputs, negative radii, and
out-of-map motion. For larger agents, filter candidate path edges through it.
Costs affect future route selection; they do not currently change walking speed.

## API: retrieve a saved world without running the game

Link `WorldData` and include only its headers:

```cpp
#include "persistence/WorldStore.h"
#include "persistence/WorldQuery.h"

auto result = world::WorldStore::Read("saves/world.json");
if (!result) {
    // Present result.error to the caller.
    return;
}
world::WorldQuery observation(std::move(*result.snapshot));
auto readyToHarvest = observation.FindTiles(TileType::Grown, true);
auto npc = observation.FindNPC("npc_01");
```

The path in this example assumes the repository root as working directory.
Offline reading does not import assets or modify a live Scene. A syntactically
valid unknown model identifier can be inspected offline; live restoration also
checks the character catalog and rejects unavailable character assets.

Other entry points:

| API | Purpose |
| --- | --- |
| `Scene::CaptureWorld()` | Get a mutable, detached data snapshot |
| `Scene::ObserveWorld()` | Get a detached query view |
| `Scene::SaveWorld(path)` / `LoadWorld(path)` | Live operations with console feedback |
| `Scene::PaintFarmTile(x, z, add)` | Add/erase a tile; the add brush preserves existing crops |
| `Scene::AddLabel(name, center)` | Return a new persistent ID; empty string on invalid input |
| `Scene::UpdateLabel(id, name, center)` / `RemoveLabel(id)` | Edit/delete by ID; false for invalid/missing data |
| `Scene::FindLabel(id)` | Live read-only pointer; invalidated by collection mutations |
| `Scene::SetTileBlocked(x, z, blocked)` | Block a tile or restore a blocked tile to grass |
| `Farm::SetTraversalCost(x, z, cost)` | Validate and update tile cost without rebuilding graphics |
| `WorldStore::Read(path)` / `Write(path, snapshot)` | File operations without a Scene |
| `WorldSerializer::Encode(snapshot)` / `Decode(json)` | Exchange data as JSON in a future tool interface |
| `WorldSerializer::Validate(snapshot)` | Empty string if valid, otherwise an explanation |
| `ScenePersistence::Restore(scene, snapshot)` | Restore an already loaded snapshot on the GL thread |

Read operations return an optional snapshot and an error. Save/restore operations
return a success flag and error. Encoding invalid data or constructing an invalid
`WorldQuery` throws `std::invalid_argument`; validate first for caller-edited data.

## Extend it

To add a field, update its plain-data section, capture/restore mapping, serializer
and validation. Add a round-trip check. Use a default for new optional fields.
For a breaking change, increase the format version and add an explicit migration
before validating. Saves now use version 2. Version 1 files migrate in memory to
empty labels and cost 1 per tile; saving writes version 2. Other versions fail.

To add a query, implement it over `WorldSnapshot` in `WorldQuery`, without reaching
back into Scene. This keeps saved-world and live-observation queries identical.
Capture once per agent decision batch rather than copying the entire grid for
every individual tile query.

Character IDs are explicitly mapped in `CharacterAssets`: keep an existing ID
stable even if an asset is renamed or moved. Tile types are stored by name, not
enum number. Foliage generator version 1 retains the current placement algorithm;
seeds reproduce placements with the same assets and generator/runtime. Increment
that version when changing placement rules, and implement compatibility before
accepting older generator data.

## Failure handling and checks

Files are limited to 16 MiB, grids to 128 tiles per side and 512 world units.
Validation checks bounds, finite numbers, crop ranges, identifiers and generation
settings. Unsupported versions, malformed files and invalid data are rejected.
Load validates and prepares a replacement farm and character model before
swapping them into the live scene. Existing rendering-library failures that abort
the process are outside this recoverable error path.

Saving writes a temporary sibling file, flushes it, copies the existing save to
`.bak`, then replaces the destination. On Windows the replacement uses
`MoveFileExW` with replacement/write-through flags. A failed normal save leaves
the previous destination intact; do not write to the same file concurrently.
To recover a backup, enter its `.bak` filename in the Scene menu and load it.

`WorldPersistenceData` tests JSON round trips, validation, backup preservation,
failed writes and queries without graphics. `EditorWorkspace` tests actual farm
mouse painting/erasing, unchanged grass buffer contents/IDs, mask updates,
crop preservation, live save/load, detached observations,
rejected loads and rendering after restore. It also checks label placement/moving,
navigation brushes, label deletion/save/load, and live NPC blocking. Data tests
cover version migration, label IDs, traversal costs, neighbor filtering, corner
blocking and movement clearance. Run:

```powershell
cmake -S . -B build -DHEARTH_ENABLE_GL_TESTS=ON
cmake --build build --config Debug --parallel 4
ctest --test-dir build -C Debug --output-on-failure
```

JSON implementation: nlohmann/json 3.11.3, vendored from its official repository
in `src/Vendor/nlohmann` with its MIT license. Header SHA-256:
`9bea4c8066ef4a1c206b2be5a36302f8926f7fdc6087af5d20b417d0cf103ea6`.
