# Editor UI: using it and extending it

The editor is a runtime workspace for the existing world. It starts paused, with
the NPC selected. Scene changes apply immediately. Use **Scene > Save World** to
preserve them, and **Load World** to restore them. See the
[world persistence and agent API guide](world-persistence.md) for the format and API.

## Everyday controls

| Control | Result |
| --- | --- |
| F1 or **Play** | Switch between the editor and first-person gameplay |
| Hold right mouse in Scene View | Capture the editor camera; WASD flies, Space rises, Shift descends |
| F3 over Scene View | Toggle camera capture; Escape releases it |
| F, Focus, or double-click a hierarchy entry | Frame the selected object |
| 1 / 2 / 3 / 4 while Scene View is focused | Select / Move / Rotate / Scale |
| Click the NPC in the scene | Select it; clicking soil/ground selects Farm/Terrain |
| Resume simulation / Pause simulation | Run or freeze world updates while keeping the editor camera usable |
| Step | Advance the paused simulation by 1/60 second |
| View menu | Reopen hidden panels or reset the workspace |

Drag panel tabs to rearrange, float or dock them. The initial layout follows the
reference: Hierarchy left, Inspector right, Scene View center, and Assets,
Animation and Console tabbed below. Dock positions and sizes persist in
`build/hearth-editor.ini` when the game is launched from `build`.
ImGui layout settings are separate from world snapshots. World snapshots preserve
object transforms, lighting, farmland, crops, player facing and foliage settings.

Click **Paint farm** in Scene View to add farmland with the mouse. Click or drag
with **Add farmland** selected; choose **Erase** (or hold Shift) to remove soil
and crops. A green/red tile highlight previews the brush. Painting pauses the
simulation; **Done** or Escape leaves paint mode. Separate patches and gaps are
supported. You can also enable the brush through the Farm Inspector.
Save through **Scene > Save World** (default `../saves/world.json`, relative to
the launch directory). Loading pauses the editor and resets NPC behavior to Idle.
Saves are manual; startup still opens the default world.

Click **Map labels & navigation** to name places and edit navigation data.
Type a name, choose **Place new label**, then click the ground. Select its marker
or list entry to rename, move or delete it. Labels preserve their IDs and centers
in the world save. Under **Navigation tiles**, paint **Blocked**, **Unblock to
grass**, or **Traversal cost**. Hover a tile to inspect its cost. Blocked prevents
walking; a higher cost means a more expensive route for a future pathfinder.
These tools reuse the farm brush and do not reload grass.

The NPC supports translation, yaw rotation and **uniform** scale. Scaling any
gizmo axis applies a uniform scale because the current character/collision model
does not support arbitrary non-uniform transforms. The Player supports position
editing; it has no visible character mesh. World, Sky, Terrain and Farm are
inspectable scene entries, not movable mesh objects.

The Animation panel follows NPC selection. Play starts the selected clip; Pause
holds its pose; Stop returns to state-driven animation. Scrubbing the timeline
also pauses the clip. Speed and Loop affect preview playback. Preview animation
can advance while world simulation is paused, without moving the NPC's physics.
Use Reload after adding compatible FBX files to `assets/fbx/people_unity/animations`.

The Assets panel scans the real asset and shader directories. Double-clicking a
known character model loads it on the NPC; double-clicking a loaded animation
previews it. Other assets show their path in Console. Right-click any entry to
copy its path. Refresh rescans files. This panel does not import arbitrary scene
objects. Console contains scene/editor command messages (up to 200), not a
redirect of every `std::cout` or OpenGL diagnostic.

## How a frame works

```mermaid
flowchart TD
    A[Application: poll events and begin ImGui frame] --> B[EditorLayer: menus and registered panels]
    B --> C[EditorContext: Scene + Renderer + EditorState + object registry]
    C --> D[Panels issue typed Scene / NPC commands]
    D --> E[Editor camera or first-person input]
    E --> F{Simulating, stepping, or playing?}
    F -->|Yes| G[Scene.Update: behavior, physics, farming, sky]
    F -->|No| H[Scene.UpdatePreview: animation only]
    G --> I[Renderer.Render]
    H --> I
    I --> J{Editor visible?}
    J -->|Yes| K[RenderTarget color texture inside Scene View]
    J -->|No| L[Window framebuffer + GameHUD]
    K --> M[Render ImGui draw data and swap buffers]
    L --> M
```

`ImGui::Image` records a reference to the viewport texture. The scene is drawn
into that texture later in the same frame, **before** ImGui submits its draw data.
Thus the viewport shows current scene edits without copying pixels to the CPU.
The render target follows the panel's content size and framebuffer DPI scale;
projection uses that target's aspect ratio. Image UVs are vertically flipped
because OpenGL and ImGui use different image origins.

## Where code belongs

| File / directory | Responsibility |
| --- | --- |
| `src/Application.cpp` | Frame order, context/backend lifetime, mode-dependent update/render calls |
| `src/scene/Scene.*` | World ownership, game updates, NPC commands and bounded command log |
| `src/Renderer.*` | Draw the scene using a camera; no ImGui, gameplay actions, or input |
| `src/editor/EditorLayer.*` | Panel registry, default docking layout, menus, editor camera and shortcuts |
| `src/editor/EditorContext.h` | Typed shared editor state, panel interface and selectable-object registration |
| `src/editor/panels/` | Individual windows: hierarchy, inspector, viewport, animation, assets and console |
| `src/editor/SceneInspectors.cpp` | Register scene objects and their property controls |
| `src/editor/MapTools.*` | Map label inspector, marker display and click placement |
| `src/editor/EditorWidgets.h` | Small reusable property widgets |
| `src/editor/EditorMath.h` | Viewport ray construction and AABB hit testing |
| `src/ui/GameHUD.*` | First-person farming feedback and controls |
| `src/player/PlayerInput.*` | First-person movement/look/jump/interact input |
| `src/persistence/` | Snapshots, validated JSON, file storage, scene restoration and agent queries |
| `src/NPC/NPC.*` | Public transform, model and preview APIs; owns character behavior and physics |
| `src/Vendor/RenderTarget.*` | Reusable OpenGL framebuffer resource ownership |
| `src/Vendor/imgui`, `src/Vendor/ImGuizmo` | Third-party GUI/docking and gizmos |

`EditorContext` contains references to objects owned elsewhere. Panels do not
delete them or keep raw pointers to an NPC's replaceable model. For example,
fetch `context.scene.npc.GetModel()` each frame: switching character models
invalidates the previous model pointer.

Selection uses `SceneObject`, a stable enum, instead of `void*` casts. For a
single NPC this is intentionally small. If you later add dynamic/multiple
entities, replace it with scene-owned entity IDs and a validated lookup; do not
store vector indices or model pointers as long-lived selection identities.

## Add your own panel

1. Add a `.cpp` in `src/editor/panels/`. Derive from `EditorPanel` and give the
   window a unique, stable title; ImGui uses it to remember docking settings.
2. Add its factory declaration to `src/editor/Panels.h`.
3. Call `AddPanel(MakeYourPanel())` in the `EditorLayer` constructor. The View
   menu automatically gains an entry.
4. Optionally dock the title in `BuildLayout()`. Use **View > Reset workspace**
   to apply that new default to an existing saved layout.

Example:

```cpp
#include "editor/Panels.h"

class FarmMetricsPanel final : public EditorPanel {
public:
    FarmMetricsPanel() : EditorPanel("Farm Metrics") {}
    void Draw(EditorContext& context) override {
        if (ImGui::Begin(Title(), &visible)) {
            auto& terrain = context.scene.farm.GetTerrain();
            ImGui::Text("Tiles per side: %d", terrain.GetNumTiles());
            ImGui::Text("World width: %.1f m", terrain.GetWorldSize());
        }
        ImGui::End(); // Always required, even if Begin returned false.
    }
};

std::unique_ptr<EditorPanel> MakeFarmMetricsPanel() {
    return std::make_unique<FarmMetricsPanel>();
}
```

The source glob includes new `.cpp` files when CMake reconfigures. Rebuild after
adding the file. GameRuntime includes the actual editor implementation, so the
application and integration tests exercise the same code.

## Add a property control

Choose the object's inspector in `SceneInspectors.cpp`. Read the current value,
draw a widget, and call a game API only when the widget changes:

```cpp
float speed = context.scene.npcSpeed;
if (ImGui::SliderFloat("Movement speed", &speed, 0.1f, 15.0f))
    context.scene.npcSpeed = speed;
```

For transforms, use the NPC API so its bounds update as well:

```cpp
auto& npc = context.scene.npc;
auto position = npc.GetPosition();
if (EditorWidgets::Vector3("Position", position))
    npc.SetTransform(position, npc.GetRotation(), npc.GetScale());
```

Use unique labels or `ImGui::PushID`/`PopID` when drawing repeated controls.
`"##hidden-label"` creates an ID without visible text. Keep persistent widget
state (search filters, chosen tabs/clips) in the panel; keep actual game state
in Scene/NPC. Do not reload textures or scan directories every frame.

## Add a selectable object

1. Give the object a typed identity in `SceneObject` (`src/scene/Scene.h`).
2. Add the game object to Scene, with initialization/update/render support as
   needed. A hierarchy entry alone does not create a world object.
3. Register an `EditorObject` in `RegisterSceneInspectors`:

```cpp
objects.push_back({SceneObject::YourObject, "Your object", [](EditorContext& c) {
    // Draw its properties and invoke its public game API here.
}});
```

The hierarchy and inspector automatically use this registration. Extend
`EditorLayer::Focus` with the object's bounds or center. If it should be selected
by clicking the world, add its hit test in `ViewportPanel` (choose the nearest
positive hit when supporting multiple objects). Add a gizmo adapter there if it
supports transforms; keep the property inspector and gizmo using the same setter.

## Add a gameplay command

Implement the action in Scene or the game object, then call that method from a
button. For example, the NPC Move button calls `Scene::SetNPCAction`; Scene
dispatches movement from `Update`, never from `Render`. This keeps behavior
independent of whether a panel is visible. `Scene::Log` adds feedback to Console.

## Input and mode boundaries

- The editor camera and first-person camera are separate instances. F1 returns
  to the controller's eye position without losing the editor camera viewpoint.
- Editor flight begins only from Scene View with RMB or F3. Text entry does not
  trigger transform shortcuts; mouse-look release and focus loss release capture.
- Simulation starts paused. Resume advances sky, foliage time, crops and NPC
  behavior. Step is consumed once. First-person gameplay always updates the world.
- Play changes mode; returning to the editor does **not** undo gameplay changes.
  Add a scene snapshot/restore system before treating Play as an isolated sandbox.
- Multi-window OS viewports are intentionally disabled; docking/floating works
  within the one GLFW window, using the existing GL context.

## Build and verify

Run from the repository root:

```powershell
cmake -S . -B build -DHEARTH_ENABLE_GL_TESTS=ON
cmake --build build --config Debug --parallel 4
ctest --test-dir build -C Debug --output-on-failure
```

Launch the game with `build` as the working directory. `EditorViewportPicking`
checks viewport rays and box selection. `EditorWorkspace` uses the real scene
and UI in a hidden GL window: docking, inspectors, actual mouse selection and
gizmo dragging, window/framebuffer resizing, pause/step, independent animation
preview, scaling bounds and F1 transitions.
It writes `build/editor-workspace.bmp` for visual inspection. GPU checks skip if
the environment cannot create a GL context.

## Third-party versions

- Dear ImGui **v1.90.4-docking**, commit
  `c6aa051629753f0ef0d26bf775a8b6a92aa213b2`, from
  https://github.com/ocornut/imgui. This is the docking counterpart of the
  previously bundled version, with matching GLFW/OpenGL3 backends.
- ImGuizmo **1.83**, commit `664cf2d73864a36b2a8b5091d33fc4578c885eca`, from
  https://github.com/CedricGuillemet/ImGuizmo. CMake defines
  `IMGUI_DEFINE_MATH_OPERATORS` for its translation unit for ImGui 1.90 compatibility.

Both MIT licenses are included beside the vendored sources. Keep core ImGui,
internal headers and backends on the same pinned version when updating them.
