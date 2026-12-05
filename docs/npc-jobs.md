# One farmer: persona and job offers

**Available now:** the game reads [Mara's persona](../assets/personas/npc_01.json)
when it creates `npc_01`. Select **NPC_01 → Persona** in the Inspector to see
her name, description, money and crop count. Edit the JSON and start a new
world to try another persona. The filename is the stable NPC ID; changing the
display name or model doesn't change that ID. Adding another file alone doesn't
spawn a second NPC.

Money and `numCrops` are starting values. In play, each successful harvest of a
Grown tile gives Mara one crop. Save World records the current traits; Load World
restores those saved values instead of resetting them from the asset. An older
save without traits initializes them from its NPC's persona file on live load.
An offline reader can inspect `WorldQuery::FindNPC(id)->traits` after checking
both optionals. The persona is descriptive text; it can't change inventory,
authorize an action, or make a blocked tile walkable.

**Proposed next step, not implemented:** give the NPC one job at a time. The
engine decides what is possible and urgent. A model chooses between equally
eligible offers when personality matters. With one eligible offer, the engine
can assign it directly without a model call.

## Which jobs should Mara receive?

For the single-farmer prototype, treat all live farm tiles as a shared field.
The existing farmland member does not establish ownership. Don't infer ownership
from a map label either: a label is a point, not a plot boundary.

| Try in order | Eligible tile | Job and completion condition |
| --- | --- | --- |
| 1. Rescue a dry crop | Growing, water level at or below 0.25 | Water; succeeds when the interaction changes it to Watered. |
| 2. Water new seeds | Seeded | Water; succeeds on Seeded → Watered. |
| 3. Collect produce | Grown | Harvest; succeeds on Grown → Plot and credits one crop exactly once. |
| 4. Sow unused soil | Plot | Plant; succeeds on Plot → Seeded. |
| 5. Wait | No eligible, reachable tile | Stay idle until a relevant tile changes or the next decision tick. |

The 0.25 threshold is a proposed tuning value. Skip Blocked, grass and withered
tiles. Exclude tiles the current movement controller cannot reach: today check
the direct segment with `CanTraverse` and the NPC's clearance. Once A* exists,
use the valid route and its traversal cost instead. Offer up to three tiles from
the **first nonempty eligible row** above. Sort by travel distance for now, then
tile Z and X for deterministic ties. If two offers are equally urgent, Mara's
preference for finishing the same row can guide the choice. Without a model,
take the first offer. Money is observable; there is no trading or seed budget yet.

## Two proposed tools

**Try one real model call locally.** From the repository root run
`py -3 tools/try_npc_tool.py`. The demo starts a loopback-only llama.cpp
server, gives Qwen Mara's persona and two sample watering offers, and lets it
choose whether to call `accept_job`. The handler checks the name and arguments,
assigns only a listed offer in memory, and returns the result to Qwen. The script
prints the call, the handler result and Qwen's reply, then stops the server.
It doesn't use the running game, create a real job, or edit a save.

The defaults use `build/qwen-demo/llama/llama-server.exe` and
`build/qwen-demo/mara-qwen-q8.gguf`. To use a different location, pass
`--server PATH --model PATH`. The runtime and converted weights are local build
artifacts; the script itself uses only the Python standard library.

To recreate the GGUF, use the [llama.cpp b12167 converter](https://github.com/ggml-org/llama.cpp/tree/b12167)
with its Python dependencies installed. From the game root, the conversion command
is `py -3 path/to/llama.cpp/convert_hf_to_gguf.py "Qwen3 2B" --outtype q8_0 --outfile build/qwen-demo/mara-qwen-q8.gguf`
(create the output directory first). Use the [Windows x64 CPU server](https://github.com/ggml-org/llama.cpp/releases/tag/b12167)
from the same release. Text-only job calls do not use an image projector.

The [machine-readable tool contract](npc-job-tools.json) specifies the arguments
and result shapes independently of an AI provider. Bind both tools to this world
and `npc_01` in the engine. The caller never supplies an NPC, a tile to overwrite,
or a new inventory value.

| Call | Engine responsibility |
| --- | --- |
| `observe_jobs({})` | Read one consistent observation. Return traits, the active or last job, and eligible offers. While busy, return no new offers. |
| `accept_job({"offerId":"offer_42"})` | Resolve that engine-issued ID to its action and tile. Recheck availability, bounds, tile state, and reachability on the simulation thread; then start the action or return a reason. |

**Example:** tile (14,15) is Growing with water 0.12; another is Grown. Mara is
idle with two crops. Observation returns this offer:

```json
{"id":"offer_42","action":"water","x":14,"z":15,"reason":"Growing crop: water 0.12 is below 0.25."}
```

Accepting it returns `{"accepted":true,"jobId":"job_7"}`. At arrival the engine
rechecks the tile and applies **water only**. On success, the next observation
reports job_7 as completed; Mara still has two crops. The ripe tile may now
qualify for the next job. A successful harvest would take her count to three.

If the player waters it **before acceptance**, return
`{"accepted":false,"reason":"stale_offer"}` and observe again. If the tile changes
**after acceptance**, or walking becomes blocked, mark that job failed and offer
new work. Arrival or starting an animation is not success. A repeated acceptance
of the same accepted offer returns the same job ID without starting work twice.
Discard offers/jobs on world load, as the current scene already resets NPC actions.

Start a decision when the NPC becomes idle, finishes/fails work, or the field
changes while idle. No per-frame model calls, job queue, or autonomous tool
execution is needed to try this design.
