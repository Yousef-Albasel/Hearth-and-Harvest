# Fine-tuning the villagers

## Train
1. Open https://colab.research.google.com, **File > Upload notebook**, pick `train_villagers.ipynb`.
2. **Runtime > Change runtime type > T4 GPU**.
3. Upload `villagers_dataset.jsonl` with the Files panel (folder icon, left).
4. **Runtime > Run all** (about an hour for ~3,300 conversations). It downloads `villagers-q4_k_m.gguf` at the end.
5. Put it in `models/` (keep the old one as `models/villagers-old.gguf` to compare). The game uses
   `models/villagers-q4_k_m.gguf` whenever it is there (see `"model"` in `assets/ai/llm.json`).

## Rebuild the dataset
`villagers_dataset.jsonl` is made by `build_dataset.py` from:
- `personas.json`: every villager's system prompt exactly as the game builds it. Refresh it after changing
  a persona or `src/ai/Prompt.cpp`: from `build/`, run `bin\Debug\ai-check.exe prompts`.
- `base_dataset.jsonl`: the first hand-written set (small talk, staying in character, hourly decisions,
  neighbour chats).
- the cases written in `build_dataset.py`: go somewhere (also "you go first, I'll follow"), follow and stop,
  asking for money or seeds, buying and selling (and answering an offer), insults, small talk with someone
  who can't stand you, and villagers walking up to ask for help. Villagers are blunt, sometimes rude, and
  curse now and then; how they feel about the player decides what they agree to.

```
python build_dataset.py          # villagers_dataset.jsonl + villagers_dataset_review.txt (easy to read)
python build_dataset.py --eval   # eval_set.jsonl: the same cases with other states, for scoring
```

## Score a model
```
python eval_villagers.py ..\..\models\villagers-old.gguf ..\..\models\villagers-q4_k_m.gguf
```
Starts its own llama-server on port 8095 (the game can stay open), asks every eval case the way the game
does, and prints, per case, how often the action is right, the JSON valid and the villager in character,
plus how often a villager who can't stand you refuses. Every miss is in `eval_report.txt`.
