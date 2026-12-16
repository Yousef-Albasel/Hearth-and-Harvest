# Installing Hearth & Harvest

This guide builds the game from source on Windows and sets up the local language model the villagers talk
with. It takes about 20 minutes, most of it downloads.

If someone gave you a packaged `HearthAndHarvest.zip`, you don't need any of this: unzip it and run
`game\HEARTH-AND-HARVEST.exe`.

## 1. What you need

| | |
|---|---|
| OS | Windows 10 or 11, 64-bit |
| Compiler | [Visual Studio 2022](https://visualstudio.microsoft.com/vs/community/) (Community is fine) with the **Desktop development with C++** workload. Make sure the **MSVC v143** build tools and a **Windows 10 or 11 SDK** are ticked. |
| CMake | 3.15 or newer on `PATH` ([cmake.org/download](https://cmake.org/download/)). 3.24+ if you want `cmake --fresh`. Visual Studio's bundled CMake also works from a Developer PowerShell. |
| Git | [git-scm.com](https://git-scm.com/download/win) |
| GPU | Any OpenGL 3.3+ card runs the game. For the villagers' model, an **NVIDIA GPU with 4 GB+ VRAM** and a recent driver (CUDA 12.4 support). Tested on an RTX 2050 4 GB. |
| Disk | About 3 GB: repo and assets, llama.cpp, and about 1.1 GB of models |

Everything else (GLFW, GLEW, Assimp, Dear ImGui, nlohmann/json, SQLite) is already in `dep/` and `src/Vendor/`.

## 2. Get the code

```powershell
git clone https://github.com/Yousef-Albasel/Hearth-and-Harvest.git
cd Hearth-and-Harvest
```

## 3. Get llama.cpp

The game is a 32-bit build, and CUDA can't run inside a 32-bit process, so the model runs in a separate
64-bit `llama-server.exe` that the game starts and stops for you.

1. Open the [llama.cpp releases page](https://github.com/ggml-org/llama.cpp/releases) and pick a recent release.
2. Download these two zips:
   - `llama-<build>-bin-win-cuda-12.4-x64.zip`
   - `cudart-llama-bin-win-cuda-12.4-x64.zip`
3. Unzip both into `tools\llama\`. Each can stay in its own subfolder. The game finds `llama-server.exe`
   anywhere under `tools\llama` and puts those folders on the server's PATH so it finds the CUDA DLLs.

```
tools\llama\
  llama-b13019-bin-win-cuda-12.4-x64\llama-server.exe ...
  cudart-llama-bin-win-cuda-12.4-x64\cudart64_12.dll ...
```

**No NVIDIA GPU?** The `bin-win-cpu-x64` zip should also work in the same place. Replies will be much
slower; this setup hasn't been measured.

## 4. Get the models

Two GGUF files go in `models\`. That folder is git-ignored, so they never get committed.

| File | Where | What for |
|---|---|---|
| `models\villagers-q4_k_m.gguf` (about 1 GB) | The fine-tuned villager model. Ask the maintainer for it, or train your own with [tools/finetune](../tools/finetune/README.md). | Conversations |
| `models\qwen2.5-1.5b-instruct-q4_k_m.gguf` (about 1.1 GB) | [Qwen/Qwen2.5-1.5B-Instruct-GGUF](https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF), file `qwen2.5-1.5b-instruct-q4_k_m.gguf` | Stock fallback if you don't have the fine-tuned one |
| `models\embed\all-MiniLM-L6-v2-Q8_0.gguf` (about 25 MB) | A Q8_0 GGUF of all-MiniLM-L6-v2, for example from [second-state/All-MiniLM-L6-v2-Embedding-GGUF](https://huggingface.co/second-state/All-MiniLM-L6-v2-Embedding-GGUF) | Memory recall |

You need one conversation model and the embedding model. The game uses the first file listed in
`assets\ai\llm.json` that exists, and if none of them does, any `.gguf` it finds in `models\`. The same
goes for `models\embed\`. So the exact file names don't matter much.

```
models\
  villagers-q4_k_m.gguf            (or the stock Qwen2.5 file)
  embed\
    all-MiniLM-L6-v2-Q8_0.gguf
```

To try another model without moving files, set `HEARTH_LLM_MODEL` to its full path before starting the game.

## 5. Build

From the repository root, in PowerShell or a Developer PowerShell for VS 2022:

```powershell
mkdir build
cd build
cmake ..
cmake --build . --config Release
```

The CMake setup forces a **Win32** (32-bit) build, because the bundled GLFW and Assimp libraries are
32-bit. If `build\` was configured for x64 before, start over once with `cmake --fresh ..` (or delete
`build\`).

A Debug build (`cmake --build .`) is for working on the code. It runs several times slower and takes
about a minute to load the village.

## 6. Run

Always run from `build\`, so the relative asset, shader and model paths resolve:

```powershell
cd build
.\bin\Release\HEARTH-AND-HARVEST.exe
```

The game opens in first-person play. The language model loads in the background for about 10 seconds;
the HUD shows "Loading the language model..." until villagers can talk. See the
[controls](../README.md#controls).

Saves go to `saves\` at the repo root (git-ignored): `world.json` for the world, `game-save.json` for the
Esc-menu save, and `village.db` for the villagers' memories.

## 7. Check the AI setup (optional)

```powershell
cd build
.\bin\Release\ai-check.exe db      # village.db and memory recall
.\bin\Release\ai-check.exe group   # a villager group chat through the model
```

## 8. Share a build

```powershell
powershell -ExecutionPolicy Bypass -File tools\package.ps1
```

This builds Release and puts the game, DLLs, MSVC runtime, assets, shaders, models and llama-server in
`dist\HearthAndHarvest\` and `dist\HearthAndHarvest.zip`.

## Troubleshooting

| Problem | Fix |
|---|---|
| CMake: *"The bundled GLFW and Assimp libraries require a Win32 MSVC target"* | Use the Visual Studio generator and a fresh build folder: `cmake --fresh ..` or `cmake .. -A Win32`. |
| Link errors about `glfw3.lib` or Assimp, or x64 vs x86 mismatch | Same fix: the build folder was configured for x64. |
| Game starts but villagers never answer | Check `saves\llama-server.log`. Usually `llama-server.exe` isn't under `tools\llama\`, or there's no `.gguf` in `models\`. |
| `llama-server` log says it can't find `cudart64_12.dll` or `cublas64_12.dll` | Unzip the `cudart-llama-bin-win-cuda-12.4-x64` zip into `tools\llama\` too. |
| CUDA out of memory | Lower `"slots"` or `"contextPerSlot"` in `assets\ai\llm.json`, or lower `"gpuLayers"` to keep part of the model on the CPU. |
| Port 8089 or 8090 already in use | If it's another llama-server, the game will use it. Otherwise change `"port"` in `assets\ai\llm.json`. |
| Window doesn't respond for a minute at start | You're running the Debug build. Use Release. |
| Missing textures, black models or shader errors | You ran the exe from somewhere other than `build\`. |
| Memory recall seems off | `models\embed\` is missing its MiniLM file; check `saves\llama-embed.log`. |

## Linux and macOS

Not supported yet. The bundled libraries are Win32 MSVC builds and the model client uses WinHTTP.
