# Hearth-and-Harvest
Just a Cozy Farming game.

First-person gameplay has no rendered player character. **F1** switches to the
debug/free-roam camera and back; **F3** toggles mouse look in free roam.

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

For GPU texture checks, configure with `-DHEARTH_ENABLE_GL_TESTS=ON`, rebuild,
and run CTest. This checks all 14 models' uploaded UVs and palette pixels using
a hidden OpenGL window; it skips when no OpenGL context is available.
