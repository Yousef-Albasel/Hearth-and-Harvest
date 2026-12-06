# Fine-tuning the villagers (optional)

The prompt fix and the in-game retry already stop "I can't help you with that". This kit goes further:
it teaches Qwen2.5-1.5B to sound like these five villagers, so replies ramble less and stay in the
village. It runs on a free Google Colab T4 GPU in about an hour.

1. If you changed a persona, refresh the prompts from `build/`: `bin\Debug\ai-check.exe prompts`
   (writes `personas.json`, the exact system prompts the game sends).
2. Open https://colab.research.google.com, **File > Upload notebook**, pick `train_villagers.ipynb`.
3. **Runtime > Change runtime type > T4 GPU**.
4. Upload `personas.json` and `player_lines.json` with the Files panel (folder icon, left).
5. **Runtime > Run all**. It downloads `villagers-q4_k_m.gguf` (about 1 GB) at the end.
6. Put it in `models/` and set `"model": "../models/villagers-q4_k_m.gguf"` in `assets/ai/llm.json`.
   Compare with `bin\Debug\ai-check.exe persona all` before and after.

What it does: Qwen2.5-7B-Instruct (4-bit) writes about 1,100 in-character replies to the 141 player lines
in `player_lines.json` (small talk, village questions, memories, off-world requests, wicked requests,
"are you an AI", insults), for every villager, with random world states and memories in the game's exact
prompt format. Replies that sound like an assistant are dropped. A LoRA (r=16, 2 epochs) is trained on
the 1.5B model on the replies only, merged, and exported as q4_k_m GGUF. Speed in the game stays the same.

Add lines to `player_lines.json` to cover more situations, for example the tier 2 action replies later.
`train_villagers.py` is the same notebook as plain Python (cells marked `# %%`).
