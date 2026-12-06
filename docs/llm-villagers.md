# Talking villagers (tier 1)

Walk up to a villager and press **E** (at Godric's stall, **T**, since E trades) to open the chat box.
Type and press **Enter**; **Esc** or walking away ends the conversation. The villager stops its job,
turns to face you, and answers in character, streamed word by word.

## How it runs

The game is a 32-bit build, and CUDA can't run inside a 32-bit process. So the model runs in
`llama-server.exe` (64-bit llama.cpp, CUDA build), which the game starts hidden in the background at
launch and stops on exit (a Windows job object kills it even if the game crashes). Replies stream over
`http://127.0.0.1:8089/v1/chat/completions` (WinHTTP, on a worker thread, so a frame never waits).

Setup: unzip the llama.cpp `bin-win-cuda-12.4-x64` and `cudart-llama-bin-win-cuda-12.4-x64` release zips
into `tools/llama/`, and put the model (Qwen2.5-1.5B-Instruct, q4_k_m GGUF) in `models/`. Settings live
in `assets/ai/llm.json`. The server's output goes to `saves/llama-server.log`. If a server is already
listening on the port, the game uses it. To try another model, set `HEARTH_LLM_MODEL` to its path.
The zips may stay in their own subfolders: the game finds `llama-server.exe` anywhere under `tools/llama`
and puts those folders on the server's PATH so it finds the CUDA dlls.

Measured on an RTX 2050 (4 GB), Debug build, Qwen2.5-1.5B q4_k_m + MiniLM both on the GPU:

| | |
|---|---|
| model load at game start | 9 s (Qwen), 4 s (MiniLM), in the background |
| first word, first turn of a chat | 0.36-0.44 s (about 240 new prompt tokens) |
| first word, later turns | 0.16-0.26 s (only the new words are processed) |
| generation | 50-77 tokens/s |
| prompt processing | about 640 tokens/s |
| embedding one sentence | about 15 ms |
| memory recall | under 2 ms |
| VRAM, game + both models | about 2.7 GB of 4 GB in total (desktop included) |
| game while a reply streams | 41-52 fps, slowest frame 25-55 ms |

The chat box shows these numbers for the last reply (first word, tok/s, cached prompt, fps).

Speed: each villager gets its own KV-cache slot (`slots`), and the game warms every slot with that
villager's persona at startup, so only the new words are processed on each turn. Within a conversation,
the earlier turns are sent exactly as before, so the cached prompt keeps growing. Replies are capped at
`maxTokens` (64) and trimmed to the last full sentence.

## The prompt

- **System** (fixed per villager): name, role, persona, backstory, personality traits in words, way of
  speaking, rules (one to three spoken sentences, no inventing what the player said).
- **First turn**: four live facts (time, what the villager is doing and owns, market prices and hours,
  who is sitting at the tavern), the 3 most recent talks with the player, and 3 more memories from recall.
- **Later turns**: only memories that the player's new words match.

## village.db

`saves/village.db`, SQLite in WAL mode (`src/ai/VillageDB.*`, amalgamation in `dep/sqlite`, FTS5 on).
Writes are queued and land in one transaction once per game hour and when a conversation ends.

| table | contents |
|---|---|
| `npcs` | id, name, role, greed/honesty/friendliness/courage (0-1), persona, backstory, speech |
| `npc_state` | money, hunger, mood, location, current_action, relationship_to_player (-1..1) |
| `memories` | npc_id, game_time, type (talk/saw/heard/did), text, importance 1-5, about_npc_id, embedding (384-float vector) |
| `memories_fts` | FTS5 index over memory text, kept in sync by triggers |
| `world_facts` | key, value, updated_at (time, prices, tavern guests) |
| `inventory` | owner_id, item, qty (villagers and the player) |
| `actions_log` | game_time, npc_id, action, target, result (for tiers 2 and 3) |

**Recall**: each memory is saved with a sentence vector from all-MiniLM-L6-v2 (384 floats, unit
length, in `memories.embedding`), made by a second small llama-server in embedding mode (port 8090,
model in `models/embed/`, the `embedding` block of `llm.json`). When the player speaks, their words are
expanded with the names role words point to ("the merchant" adds Godric), embedded (about 15 ms), and
the candidates are scored

`1.0 x keyword match (FTS5 bm25) + 1.2 x meaning (cosine) + 0.6 x importance + 0.5 x recency`

Candidates are the keyword matches, the 20 closest vectors, and the 20 most important and 20 most recent
memories. Cosine is computed in C++ over the villager's vectors (well under a millisecond for hundreds).
Recency halves about once a game day. If the embedding server is missing or takes over half a second,
recall falls back to keywords alone, and the memory is saved without a vector. Memories without one are
embedded in the background at the next start. Changing the embedding model clears the old vectors.
Each talk memory's importance comes from cheap cues in what the player said (names, promises, money,
theft, loss...).

Personas (`assets/personas/*.json`) gained optional `traits`, `backstory` and `speech` fields.

## Checking without the game

`build/bin/Debug/ai-check.exe db` exercises the database and recall; `ai-check embed` checks recall by
meaning (questions that share no words with the memory); `ai-check chat` starts the server
and holds a short conversation, printing the first-word time and tokens per second; `ai-check neighbours`
runs four villager-to-villager chats with the game's prompts. Run them from `build/`.

## Villagers talking to each other

`src/ai/Chatter.cpp`. Once a second the game looks for two villagers within 3.5 m of each other, neither
walking, who have not chatted in the last 3 game hours. They stop, face each other and trade three lines:
A opens, B answers, A closes. Each line is an ordinary villager reply (same persona prompt, same JSON,
the speaker's own cache slot) streamed into a speech bubble over their head (`GameHUD.cpp`, shown within
22 m). The first user message is `NeighbourPrompt()` in `src/ai/Prompt.cpp`: the speaker's world facts,
up to three memories about the other villager, and for A, something on its mind to pass on. One chat at
a time, 8 seconds apart, paused while the player's own conversation is being answered; the player
talking to either of them ends it.

Gossip: A's news is its most important memory of the last 72 game hours (importance 3 or more) that is
not about B and has not been told to B yet. After the chat A keeps a `talk` memory about B, and B keeps a
`heard` memory about A (one importance lower, so news fades after a few retellings) or a `talk` memory if
there was no news. A `report` said in a chat is overheard by everyone within 10 m (`heard`, importance 4).
Other actions are logged and queued in `requestedActions` like the player's.

## Actions (format fixed for tiers 2 and 3)

Every reply is one JSON object, held to it by a grammar (`kReplySchema` in `src/ai/Prompt.h`). The game
streams only the `"say"` text to the chat window and reads the action when the reply ends:

```
{"action":"go_to","amount":0,"say":"Aye, I'll save you a seat by the fire.","target":"tavern"}
```

| action | target | amount |
|---|---|---|
| say_only | (empty) | 0 |
| go_to | tavern, market, plaza, home, field, barn | 0 |
| follow_player | (empty) | 0 |
| give, sell, buy | seeds, crops, coins, drink | how many |
| refuse | (empty) | 0 |
| steal | stall, player, or a villager's name | 0 |
| report | the wrongdoer's name | 0 |

Each action goes to `actions_log`, into the talk's memory ("you chose to go_to tavern"), and onto
`Dialogue::requestedActions`, which the tier 2 executor will read to move the villager or trade.

Tier 3 hourly decisions use `DecisionPrompt()` (clock, hunger, mood, coins, crops, seeds, what the villager
saw and heard) and `kDecisionSchema`, with `"thought"` instead of `"say"`:

```
{"action":"steal","amount":0,"target":"stall","thought":"Godric is at the tavern and my purse is empty."}
```

The fine-tuned model (`tools/finetune`) is trained on these formats (replies, hourly decisions and neighbour chats), so changing them means retraining.

## Next tiers

Tier 2: an executor that turns `requestedActions` into movement and trades. Tier 3: every game hour, ask
each awake villager `DecisionPrompt()` and run the answer the same way; the `heard` memories from
neighbour chats feed its "You heard" list.
