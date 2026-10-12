# Hearth-and-Harvest
Just a Cozy Farming game.

The game opens in a dockable editor workspace. **F1** switches to first-person
play and back. Hold **right mouse** in Scene View to fly, or toggle capture with
**F3**. First-person gameplay has no rendered player character.

See the [editor extension guide](docs/editor-guide.md) for controls, the frame-flow
diagram, panel registration, inspectors, selection, gizmos, and examples of adding
your own UI. **View > Reset workspace** restores the default layout.

See [the model, animation, and camera diagram](docs/model-animation.md) for the
Vendor runtime and game-specific adapter responsibilities.

Character models load shared FBX animations automatically. See
[Adding animations](assets/fbx/people_unity/animations/README.md) for the drop-in
folder, NPC preview controls, and state filenames.

Build and run the animation checks:

```powershell
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

Run the game with `build` as its working directory so its existing relative
asset and shader paths resolve correctly.

For GPU and editor checks, configure with `-DHEARTH_ENABLE_GL_TESTS=ON`, rebuild,
and run CTest. This checks all 14 models' uploaded UVs and palette pixels, plus
the actual editor's docking, picking, gizmos, preview and mode transitions using
hidden OpenGL windows; GPU tests skip when no OpenGL context is available.
