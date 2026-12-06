# Fine-tuning the villagers

This kit teaches Qwen2.5-1.5B to sound like these five villagers and to pick the right action, both when it
talks (tier 2) and when it decides what to do each hour (tier 3). It runs on a free Google Colab T4 GPU in
about 25-35 minutes.

## The dataset (already written)

`villagers_dataset.jsonl` holds 1,195 conversations (1,295 answers) in the game's exact prompts and JSON:

- 795 replies: every villager answers all 159 lines in `player_lines.json` (small talk, village questions,
  memories, off-world and wicked requests, "are you an AI", insults, and 18 requests that call for an action),
  each with a random but consistent world state (time, coins, market, who is at the tavern, earlier talks).
- 100 two-turn chats, in the cached-prompt shape the game uses.
- 300 hourly decisions (60 per villager) from hunger, mood, coins, crops, seeds, and what they saw or heard.

Read it in `villagers_dataset_review.txt`: one block per conversation, the situation in one line and the answer
with its action. Every answer is checked by `build_dataset.py`: valid action and target, an amount for trades,
the action fits the request, one to four sentences, nothing that sounds like an assistant.

## Train

1. Open https://colab.research.google.com, **File > Upload notebook**, pick `train_villagers.ipynb`.
2. **Runtime > Change runtime type > T4 GPU**.
3. Upload `villagers_dataset.jsonl` with the Files panel (folder icon, left).
4. **Runtime > Run all**. It shows ten conversations it never saw (written answer vs the model's), then
   downloads `villagers-q4_k_m.gguf` (about 1 GB).
5. Put it in `models/` and set `"model": "../models/villagers-q4_k_m.gguf"` in `assets/ai/llm.json`.
   Compare with `bin\Debug\ai-check.exe persona all` before and after.

## Changing the data

- Answers live in `answers/<Villager>.txt`, one per line: `<id> <action> <target or -> <amount> | words`.
  Two-turn chats have `<id>a` and `<id>b`.
- `python build_dataset.py jobs` rebuilds the prompts (seeded, so the ids stay the same) and writes
  `work/view_<Villager>.txt`, one short line per prompt to write against.
- `python build_dataset.py assemble` checks every answer and writes the dataset and the review file.
- If a persona or the prompt changes, run `bin\Debug\ai-check.exe prompts` from `build/` first (it writes
  `personas.json`, the exact system prompts the game sends), then `assemble` again.

The action list and both JSON formats are fixed in `src/ai/Prompt.h`. Keys are sorted with no spaces, exactly
as llama-server's grammar and the game write them. `train_villagers.py` is the same notebook as plain Python
(cells marked `# %%`).
