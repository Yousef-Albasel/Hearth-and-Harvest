# Adding animations

1. Export an FBX animation using the same character skeleton as `../Walking.fbx`
   (the people_unity rig: `Armature`, `Root`, `Pelvis`, `Thigh_L`, etc.).
   Use one animation take per file. Animation-only exports are supported.
2. Put it in this folder, for example `Running.fbx` or `Waving.fbx`. Files beside
   the original `../Walking.fbx` are also discovered. This folder takes priority
   if both locations contain the same clip name.
3. In **NPC Controls**, click **Reload Animations**. Choose the clip from
   **Animation**, then click **Play Animation**. Adjust **Playback Speed** or
   disable **Loop Preview** to play once and hold the last frame.
4. Click **Stop Preview** to return to the NPC's current state. Starting an NPC
   action also stops the preview. New clips load automatically on model changes.

No rebuild is needed to add, replace, or remove a clip. Replacing a file and
clicking Reload Animations refreshes the cached animation data.

## Automatic state names

These exact, case-sensitive filenames replace the procedural animation for an
existing NPC state. Other names are available for preview and code-driven use.

| File | NPC state |
| --- | --- |
| `Idle.fbx` | Idle |
| `Walking.fbx` | Walking; overrides the original `../Walking.fbx` |
| `Running.fbx` | Running |
| `UsingTool.fbx` | Using a tool |
| `Jumping.fbx` | Jumping |

State animations currently loop while their state is active. Preview playback
has a separate clock, speed, and loop setting. Missing or incompatible clips
fall back to procedural animation; import errors are written to the console.

The original Walking.fbx remains supported in its current location. All loaded
clips are shared across the 14 character models. Target limb lengths and skin
bind poses are preserved; horizontal root travel is removed to keep the mesh
aligned with NPC movement and collision.

## Export compatibility

Use this project's rig when creating/exporting clips. An unrelated Mixamo rig
with names such as `mixamorig:LeftUpLeg` requires retargeting in a 3D editor
before export. Namespace prefixes are ignored, but different bone names and
hierarchies are not automatically converted. Morph animation and animated bone
scaling are not supported. Export with a consistent rest pose and bone axes.

## Code API

Game code uses `CharacterModel`, which selects the texture, discovers clips,
and maps procedural body parts to the people rig. `CharacterAssets` owns the
asset paths, state names, and rig policy.

The reusable runtime is in `src/Vendor/Model`. `vendor::Model::LoadAnimation`
registers a named clip with a caller-supplied `AnimationBinding`.
`vendor::AnimationPlayback` carries the current/previous clip, time, blend, and
loop settings. `EvaluatePose()` returns skinning matrices for `RenderWithBones()`.
`vendor::AnimationRig` provides CPU-only keyframe sampling and local-pose blending.

See [the architecture diagram](../../../../docs/model-animation.md).
