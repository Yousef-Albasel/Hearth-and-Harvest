# Fine-tuning the villagers (optional)

The prompt fix and the in-game retry already stop "I can't help you with that". This kit goes further:
it teaches Qwen2.5-1.5B to sound like these five villagers and to pick the right action when it talks
(tier 2) and when it decides what to do each hour (tier 3). It runs on a free Google Colab T4 GPU in about 60-75 minutes.

1. If you changed a persona, refresh the prompts from `build/`: `bin\Debug\ai-check.exe prompts`
   (writes `personas.json`, the exact system prompts the game sends).
2. Open https://colab.research.google.com, **File > Upload notebook**, pick `train_villagers.ipynb`.
3. **Runtime > Change runtime type > T4 GPU**.
4. Upload `personas.json` and `player_lines.json` with the Files panel (folder icon, left).
5. **Runtime > Run all**. It downloads `villagers-q4_k_m.gguf` (about 1 GB) at the end.
6. Put it in `models/` and set `"model": "../models/villagers-q4_k_m.gguf"` in `assets/ai/llm.json`.
   Compare with `bin\Debug\ai-check.exe persona all` before and after.

What it does: Qwen2.5-7B-Instruct (4-bit) writes about 1,300 answers in the game's exact prompt and JSON
format, for every villager, with random world states and memories:

- Replies to the 159 player lines in `player_lines.json` (small talk, village questions, memories, off-world
  and wicked requests, "are you an AI", insults, and `requests` that call for an action), plus two-turn chats.
  Each is `{"action":..,"amount":..,"say":..,"target":..}` (tier 2). A line in `requests` lists the actions
  that fit, and an answer with another action is thrown away.
- 60 hourly decisions per villager: clock, hunger, mood, money, what they saw and heard, answered as
  `{"action":..,"amount":..,"target":..,"thought":..}` (tier 3), so a greedy, broke villager who saw an
  open coin box may steal and an honest one may report.

Answers that sound like an assistant, aren't valid JSON, or use an unknown action or target are dropped
(each gets a second try). Keys are written sorted with no spaces, exactly as llama-server's grammar and the
game write them. A LoRA (r=16, 2 epochs) is trained on the 1.5B model on the answers only, merged, and
exported as q4_k_m GGUF. Speed in the game stays the same.

The action list and both formats are fixed in `src/ai/Prompt.h`. If they change, update `train_villagers.py`
and run `ai-check prompts` again before training. `train_villagers.py` is the same notebook as plain Python
(cells marked `# %%`).
