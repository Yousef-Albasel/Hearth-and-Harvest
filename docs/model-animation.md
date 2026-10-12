# Model, animation, and camera flow

This describes the current implementation after the Vendor refactor and removal
of the rendered player character. The game has first-person movement and a
detached free-roam camera. Only NPCs use character models and animations.

```mermaid
flowchart TD
    subgraph Game[Game code]
        Input[Keyboard and mouse]
        FP[FirstPersonController<br/>Movement, jumping, terrain contact]
        Free[EditorLayer free-roam controls<br/>F1 switch, RMB / F3 mouse look]
        NPC[NPC<br/>Actions, state, preview clock]
        Assets[CharacterAssets<br/>Model paths, clip discovery, rig rules, palette]
        Adapter[CharacterModel<br/>Game-facing adapter]
        Procedural[Procedural animations / Skeleton<br/>Fallback pose]
        Input --> FP
        Input --> Free
        NPC --> Adapter
        NPC --> Procedural --> Adapter
        Assets --> Adapter
    end
    subgraph Vendor[Reusable Vendor code]
        Camera[Camera<br/>View matrix]
        Model[Model<br/>Mesh buffers, named clips, skinning matrices]
        Rig[AnimationRig<br/>Keyframe cache, sampling, pose blending]
        Texture[Texture<br/>Image upload and sampling]
        FP --> Camera
        Free --> Camera
        Adapter --> Model
        Model <--> Rig
        Assets --> Texture
        Texture --> Model
    end
    Files[(FBX models / animation clips)] --> Model
    Model --> Draw[Game shader and OpenGL draw<br/>Animated NPCs in the world]
    Camera --> Draw
```

## Ownership and boundaries

| Location | Responsibility |
| --- | --- |
| `src/Vendor/Model/Model.*` | Assimp mesh import, authored UVs, GPU buffers, named clips, skinning matrices, drawing |
| `src/Vendor/Model/AnimationRig.*` | Full node hierarchy, bind poses, cached clip data, interpolation, looping, caller-configured translation and rig validation |
| `src/Vendor/Texture.*` | Reusable image upload; filtering selected by its caller |
| `src/character/CharacterAssets.*` | The 14 character choices, asset directories, people-rig names, state-to-clip names, shared palette choice |
| `src/character/CharacterModel.*` | Adapts the game's skeleton and asset policy to the Vendor runtime |
| `src/character/CharacterAnimation.*` | Game-specific procedural NPC fallback poses |
| `src/NPC/NPC.*` | Movement, farming actions, state transitions, animation/preview time, world transform |
| `src/player/FirstPersonController.*` | Invisible first-person movement and terrain contact; no mesh or skeleton |
| `src/scene/Scene.*` | Owns world objects, updates behavior and physics, dispatches gameplay commands |
| `src/editor/` | Dockable panels, object selection, inspectors, animation preview and editor camera |
| `src/player/PlayerInput.*` | First-person keyboard/mouse input and interaction commands |
| `src/Renderer.*` | Scene rendering into the editor viewport or game window |

`ModelRuntime` is a separate CMake library built entirely from Vendor sources.
It does not include `NPC`, `Skeleton`, `BodyPart`, `CharacterState`, or game asset
paths. Game code supplies `AnimationBinding`, `AnimationPlayback`, optional named
joint rotations, and a texture. The generic-rig test links no game source files.

## Loading a character

1. NPC asks `CharacterModel` to load a `ModelType`.
2. `CharacterAssets` resolves the FBX path, palette, and animation directories.
3. `vendor::Model` imports vertices, normals, original UVs, weights, and the full
   node hierarchy. Inverse-bind matrices establish the mesh's rest pose.
4. `CharacterModel` assigns the shared palette and registers discovered clips
   with the people-rig policy from `CharacterAssets`.
5. Immutable source clip data is cached by path and modification time. Each
   target rig keeps its own channel bindings and rest transforms.

## Each frame

1. NPC advances its state/preview clock. States without FBX clips update the
   procedural skeleton.
2. NPC supplies a playback description and world transform to `CharacterModel`.
3. The adapter converts procedural rotations to a map of named joint rotations.
4. The runtime blends local poses, evaluates parents before children, and
   multiplies global joint transforms by inverse-bind matrices.
5. The shader skins the mesh and samples the palette. UVs are preserved, image
   rows flip once, and palette filtering avoids mixing neighboring swatches.

The current shader supports 100 bones and four weights per vertex. Compatible
bone names/axes are required; this is not automatic retargeting between unrelated
skeletons. Morph animation and animated scaling are still outside this runtime.

## Camera controls

- The editor opens paused. Hold RMB over Scene View or toggle F3 for free roam:
  WASD flies, Space/Shift move up/down. Escape releases mouse capture.
- F1 or Play enters first person. WASD moves, Shift runs, Space jumps, mouse
  looks, and E interacts with the farm beneath the controller.
- F1 returns to the editor and its separate camera. The controller stays parked
  while editing. Resume/Step controls world simulation; animation previews can
  run independently while the world is paused.
- There is no third-person mode, F5 camera toggle, player mesh, or player animation.

See [the editor extension guide](editor-guide.md) for the frame diagram, panel
registration and property controls.

## Validation

CTest covers the 14 character rigs and available FBX clips, a non-human
single-joint rig without game policy, first-person movement/grounding, and optional
OpenGL checks of the texture data and the actual `CharacterModel` adapter.
