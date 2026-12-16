<p align="center">
  <img src="docs/images/banner.jpg" alt="Hearth & Harvest" width="100%">
</p>

<p align="center">
  <b>A cozy first-person farming game where the villagers run on a local language model.</b><br>
  C++17 · OpenGL · Dear ImGui · llama.cpp · SQLite
</p>

<p align="center">
  <a href="docs/INSTALL.md"><b>Install guide</b></a> ·
  <a href="#controls">Controls</a> ·
  <a href="#how-the-villagers-think">How the villagers think</a> ·
  <a href="docs/technical-notes.md">Technical notes</a>
</p>

---

Hearth & Harvest is a small village of farmers, a merchant and a tavern keeper. Each villager has a
persona, a house, a fenced plot, money, seeds and needs. They plan their own days: they till, plant, water
and harvest, carry crates to the barn, sell at the plaza, buy seeds, eat, sleep, gossip, and go to the
tavern in the evening. You move in next door, farm your own land, trade, and talk to anyone in plain
English. Replies come from a small fine-tuned model running on your own GPU through llama.cpp, and the
game checks everything the model asks for against its own rules.

## Screenshots

| | |
|---|---|
| ![The village](docs/images/shot_village.png) | ![The plaza](docs/images/shot_plaza.png) |
| ![The tavern garden](docs/images/shot_tavern.png) | ![Dusk on the plaza](docs/images/shot_dusk.png) |
| ![Your house](docs/images/shot_player_house.png) | ![Night, lanterns lit](docs/images/shot_night.png) |

| Talking to a villager | Trading at Godric's stall |
|---|---|
| ![Chat](docs/images/ui_chat.png) | ![Market](docs/images/ui_market.png) |

| Inside your house | Crops, seedling to ripe |
|---|---|
| ![House interior](docs/images/house_inside.jpg) | ![Crops](docs/images/crops.jpg) |

## Features

**A village that lives on its own**
- Ten farmers, plus Godric the merchant and Bram the tavern keeper. Each one is a JSON persona in
  `assets/personas/` with a name, temperament, likes, drives, money and seeds.
- Needs (hunger, energy, social, fun) drain every game hour. When a villager's job queue runs dry, a
  utility planner scores every option (sleep, eat, farm, sell, buy seeds, chat, visit a friend, tavern,
  chores, chase off raiders) and the winner's jobs go into the queue.
- Villagers walk A* routes on the tile grid and collide with buildings, fences and trees.
- Trouble turns up now and then: crows in the fields, a fox, a thief.

**Farming and trade**
- Seven crops (wheat, corn, carrot, pumpkin, turnip, melon, cabbage), each with four growth stages.
  Crops need water and wither if left dry.
- Harvests go into crates, get carried to the barn, and are sold at the plaza market at prices from
  `assets/world/market.json`. A few seed kinds are on sale each day.
- Your own house, with doors, a bed you can sleep in to skip the night, and a plot to farm.

**Talking villagers**
- Walk up to anyone and type. Replies stream word by word from a local model in about a third of a second.
- Villagers remember: conversations and deeds go into `saves/village.db` (SQLite), and the most relevant
  memories are recalled with sentence embeddings.
- They ask you for help, remember the favours you did, gossip about you to each other in group chats,
  and like you more or less for it. How they feel about you decides what they agree to.

**World and tools**
- One global clock drives the day (20 real minutes by default), lighting, lanterns at dusk and crop growth.
- Soft sun shadows, sky ambient, horizon haze, swaying foliage, real ponds.
- Esc menu with save and load. The whole world state is saved to JSON.
- **F1** opens a dockable editor: paint farmland, place map labels, inspect every villager's needs, plan
  and job queue, change the clock, tune shadows.
- `tools/package.ps1` builds a zip that players can unzip and run.

## How the villagers think

```mermaid
flowchart LR
    clock[Game clock] --> needs[Needs and chores]
    needs --> planner[Utility planner]
    persona[Persona JSON] --> planner
    planner --> queue[Job queue]
    queue --> world[Walk, farm, trade, eat, sleep]
    player[You type a line] --> prompt[Prompt builder]
    persona --> prompt
    memory[(village.db memories)] --> prompt
    embed[MiniLM embeddings] --> memory
    prompt --> llm[llama-server: fine-tuned Qwen2.5 1.5B]
    llm --> reply[Reply and proposed action]
    reply --> check{Game rules check}
    check -->|allowed| world
    check -->|refused| reply2[Villager says no]
    world --> memory
```

The game, not the model, owns the world. The planner decides what a villager does each hour without
any model at all. The model only talks, and when a reply proposes an action (follow me, give coins,
sell seeds, accept a quest) the game checks it against the villager's inventory, money and the rules
before anything happens. The model runs in a separate 64-bit `llama-server.exe` that the game starts in
the background and stops on exit, so it never blocks a frame.

More detail: [Talking villagers](docs/llm-villagers.md) · [Living villagers](docs/living-villagers.md) ·
[Market and tavern](docs/market-and-tavern.md) · [Fine-tuning](tools/finetune/README.md)

## Quick start

You need Windows 10 or 11, Visual Studio 2022 with C++, CMake, and ideally an NVIDIA GPU.
The full walkthrough, including where to get the models, is in **[docs/INSTALL.md](docs/INSTALL.md)**.

```powershell
git clone https://github.com/Yousef-Albasel/Hearth-and-Harvest.git
cd Hearth-and-Harvest
# put llama.cpp in tools\llama\ and the .gguf models in models\ (see INSTALL.md)
mkdir build; cd build
cmake ..
cmake --build . --config Release
.\bin\Release\HEARTH-AND-HARVEST.exe
```

## Controls

| Key | Action |
|---|---|
| W A S D, mouse | Walk and look |
| Shift | Run |
| Space | Jump (wakes you up when sleeping) |
| E | Interact: talk to a villager, trade at Godric's stall, sleep in your bed, or farm the tile you look at (till, plant, water, harvest) |
| T | Talk to Godric (at his stall E opens trading) |
| Q | Switch which seed you plant |
| 1 to 5, or W/S and Enter | Pick a deal in the trade panel |
| Enter / Esc | Send a line / leave a conversation |
| Esc | Pause menu: resume, save, load, quit |
| F1 | Toggle the editor |
| F8 | Show the exact prompts the villagers' model received |

In the editor, hold the right mouse button in Scene View to fly, or press F3 to toggle mouse capture.

## Project layout

```
src/
  NPC/          villagers: personas, needs, utility planner, job planner, activities
  ai/           llama-server client, prompts, dialogue, group chats, SQLite memory
  environment/  farm tiles, crops, terrain, grass, foliage, colliders, pathfinding
  scene/        the village, doors, the scene that ties it together
  engine/       game clock, map editor
  render/ res/  renderer and shaders
  editor/       F1 editor panels and inspectors
  ui/           in-game HUD, chat box, trade panel, menu
  persistence/  world save/load and a query API for tools and agents
assets/         models (CC0), personas, village layout, market prices, LLM settings
tools/          ai-check, village-shot, hud-preview, packaging, crate and crop generators, fine-tuning
docs/           design notes and guides
```

## Credits

All third-party 3D models are CC0, from Kenney, Quaternius and other OpenGameArt authors. The full list
is in [assets/CREDITS.md](assets/CREDITS.md). Crops, crates and the player's house were made for this
project in Blender. The villagers run on [llama.cpp](https://github.com/ggml-org/llama.cpp) with a
fine-tuned [Qwen2.5-1.5B-Instruct](https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct), and recall
memories with [all-MiniLM-L6-v2](https://huggingface.co/sentence-transformers/all-MiniLM-L6-v2).
