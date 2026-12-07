# Fine-tuning the villagers

1. Open https://colab.research.google.com, **File > Upload notebook**, pick `train_villagers.ipynb`.
2. **Runtime > Change runtime type > T4 GPU**.
3. Upload `villagers_dataset.jsonl` with the Files panel (folder icon, left).
4. **Runtime > Run all** (about 30 minutes). It downloads `villagers-q4_k_m.gguf` at the end.
5. Put it in `models/`. The game uses `models/villagers-q4_k_m.gguf` whenever it is there (see `"model"` in
   `assets/ai/llm.json`), and the stock Qwen model otherwise.
