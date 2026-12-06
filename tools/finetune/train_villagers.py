# %% [markdown]
# # Hearth and Harvest: fine-tune the villagers (free Colab, T4 GPU)
#
# 1. Runtime > Change runtime type > **T4 GPU**.
# 2. Upload `villagers_dataset.jsonl` (from `tools/finetune/`) with the Files panel on the left.
# 3. Runtime > **Run all**. About 25-35 minutes in total.
# 4. Download `villagers-q4_k_m.gguf` at the end, put it in `models/`, and set `"model"` in
#    `assets/ai/llm.json` to `../models/villagers-q4_k_m.gguf`.
#
# The dataset is already written (by `build_dataset.py` and the answer files in `answers/`): 1,195 conversations in
# the game's exact prompts and JSON format, chat replies {"action","amount","say","target"} (tier 2) and hourly
# decisions {"action","amount","target","thought"} (tier 3). Read it before training if you like.
# Step B: a LoRA on Qwen2.5-1.5B-Instruct learns from it.
# Step C: the result is merged and exported as a q4_k_m GGUF for llama.cpp.

# %%
!pip install -q unsloth
!pip install -q --upgrade --no-deps "trl" "peft" "accelerate" "bitsandbytes"

# %%
import json, random
from collections import Counter
random.seed(7)
rows = [json.loads(l) for l in open("villagers_dataset.jsonl", encoding="utf-8")]
print(len(rows), "conversations;", Counter(r["kind"] for r in rows))
print("actions:", Counter(json.loads(r["messages"][2]["content"])["action"] for r in rows))
held_out = rows[-10:]  # kept out of training for the quick look
with open("train.jsonl", "w", encoding="utf-8") as f:
    for r in rows[:-10]: f.write(json.dumps({"messages": r["messages"]}, ensure_ascii=False) + "\n")

# %% [markdown]
# ## Step B: LoRA on Qwen2.5-1.5B-Instruct (replies only are learned)

# %%
from unsloth import FastLanguageModel
from unsloth.chat_templates import train_on_responses_only
from datasets import load_dataset
from trl import SFTTrainer, SFTConfig

model, tok = FastLanguageModel.from_pretrained("unsloth/Qwen2.5-1.5B-Instruct", max_seq_length=2048, load_in_4bit=False)
model = FastLanguageModel.get_peft_model(model, r=16, lora_alpha=16, lora_dropout=0,
    target_modules=["q_proj", "k_proj", "v_proj", "o_proj", "gate_proj", "up_proj", "down_proj"],
    use_gradient_checkpointing="unsloth", random_state=7)

ds = load_dataset("json", data_files="train.jsonl", split="train")
ds = ds.map(lambda b: {"text": [tok.apply_chat_template(m, tokenize=False) for m in b["messages"]]}, batched=True)

trainer = SFTTrainer(model=model, tokenizer=tok, train_dataset=ds, args=SFTConfig(
    dataset_text_field="text", max_seq_length=2048, per_device_train_batch_size=2, gradient_accumulation_steps=4,
    num_train_epochs=2, learning_rate=2e-4, lr_scheduler_type="cosine", warmup_steps=10, logging_steps=10,
    optim="adamw_8bit", weight_decay=0.01, fp16=True, output_dir="out", report_to="none", seed=7))
trainer = train_on_responses_only(trainer, instruction_part="<|im_start|>user\n", response_part="<|im_start|>assistant\n")
trainer.train()

# %% [markdown]
# ## Quick look: ten conversations it never saw. Written answer first, then the model's.

# %%
FastLanguageModel.for_inference(model)
for r in held_out:
    msgs = r["messages"][:2]
    ids = tok.apply_chat_template(msgs, add_generation_prompt=True, return_tensors="pt").to("cuda")
    out = model.generate(input_ids=ids, max_new_tokens=110, temperature=.7, do_sample=True)
    print(msgs[1]["content"].split("\n")[-1][:100])
    print("  written:", r["messages"][2]["content"])
    print("  model:  ", tok.decode(out[0][ids.shape[1]:], skip_special_tokens=True))

# %% [markdown]
# ## Step C: export for llama.cpp, then download

# %%
model.save_pretrained_gguf("villagers", tok, quantization_method="q4_k_m")
import glob, shutil
gguf = [f for f in glob.glob("villagers*/**/*.gguf", recursive=True) + glob.glob("*.gguf") if "q4_k_m" in f.lower()][0]
shutil.copy(gguf, "villagers-q4_k_m.gguf")
from google.colab import files
files.download("villagers-q4_k_m.gguf")
# If the export step fails on a newer Unsloth: model.save_pretrained_merged("merged", tok, save_method="merged_16bit"),
# then convert "merged" with llama.cpp's convert_hf_to_gguf.py and quantize to q4_k_m with llama-quantize.
