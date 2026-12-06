# %% [markdown]
# # Hearth and Harvest: fine-tune the villagers (free Colab, T4 GPU)
#
# 1. Runtime > Change runtime type > **T4 GPU**.
# 2. Upload `personas.json` and `player_lines.json` (from `tools/finetune/`) with the Files panel on the left.
# 3. Runtime > **Run all**. About 60-75 minutes in total.
# 4. Download `villagers-q4_k_m.gguf` at the end, put it in `models/`, and set `"model"` in
#    `assets/ai/llm.json` to `../models/villagers-q4_k_m.gguf`.
#
# Step A: a larger model (Qwen2.5-7B-Instruct, 4-bit) writes in-character answers in the game's exact prompt
# and JSON format: conversation replies {"action","amount","say","target"} (tier 2) and hourly decisions
# {"action","amount","target","thought"} (tier 3). Answers that sound like an assistant, are not valid JSON,
# or pick an action that doesn't fit the line are thrown away.
# Step B: a LoRA on Qwen2.5-1.5B-Instruct learns from them.
# Step C: the result is merged and exported as a q4_k_m GGUF for llama.cpp.

# %%
!pip install -q unsloth
!pip install -q --upgrade --no-deps "trl" "peft" "accelerate" "bitsandbytes"

# %%
import json, random, re, gc
random.seed(7)
personas = json.load(open("personas.json"))
lines = json.load(open("player_lines.json"))
lines.pop("_comment", None)
print(len(personas), "villagers;", sum(len(v) for v in lines.values()), "player lines")

# %% [markdown]
# ## World states in the game's format (src/ai/Dialogue.cpp, WorldFacts)

# %%
NAMES = [p["name"] for p in personas]
DOING = {
    "farmer": ["watering your plot", "harvesting your plot", "planting seeds", "taking a short break", "resting at home",
               "on your way to: sell crops at the market", "chatting at the plaza", "visiting the tavern"],
    "tavern_keeper": ["serving customers at the tavern", "taking a short break", "resting at home"],
    "merchant": ["serving customers at the market stall", "on your way to: the other stall", "taking a short break",
                 "visiting the tavern"],
}

def period(hour):
    if hour < 5: return "night"
    if hour < 12: return "morning"
    if hour < 17: return "afternoon"
    if hour < 21: return "evening"
    return "night"

def world_facts(p):
    day, hour, minute = random.randint(1, 6), random.randint(6, 22), random.choice([0, 15, 30, 45])
    h = hour + minute / 60
    money = random.randint(0, 40) if p["role"] != "merchant" else random.randint(60, 160)
    s = f"Now: Day {day}, {hour:02d}:{minute:02d} ({period(h)}). You are {random.choice(DOING[p['role']])}, with {money} coins"
    if p["role"] == "farmer":
        s += f", {random.randint(0, 12)} crops and {random.randint(0, 12)} seeds"
    s += ".\n"
    market_open = 8 <= h < 18
    s += f"Market: crops sell for 5 coins, seeds cost 2, open 8:00-18:00, now {'open' if market_open else 'closed'}"
    if p["name"] != "Godric":
        s += "; Godric is at his stall" if market_open and random.random() < .8 else "; Godric is away from the stalls"
    s += ".\n"
    tavern_open = 10 <= h < 23
    guests = [n for n in NAMES if n not in (p["name"], "Bram") and random.random() < (.5 if h >= 18 else .1)] if tavern_open else []
    s += (f"Tavern: a drink costs 3 coins, open 10:00-23:00, now {'open' if tavern_open else 'closed'}; "
          f"sitting there now: {', '.join(guests) if guests else 'nobody'}.")
    return s, day, h

def memory_block(day, told):
    if not told:
        return "You have never spoken with this traveller before.\n"
    out = "Your earlier talks with this traveller (the person in front of you; speak to them as 'you'):\n"
    for i, (line, answer) in enumerate(told):
        d = max(1, day - len(told) + i)
        out += f"- Day {d} {random.choice(['morning', 'afternoon', 'evening'])}: the traveller told you \"{line}\" and you answered \"{answer}\"\n"
    return out

ACKS = ["Is that so?", "Well, well.", "I'll remember that.", "Good to know, friend.", "Hm, interesting."]

def first_turn(p, line, memories=True):
    facts, day, _ = world_facts(p)
    told = []
    if memories and random.random() < .5:
        told = [(t, random.choice(ACKS)) for t in random.sample(lines["tell"], random.randint(1, 3))]
    return "[" + facts + "\n" + memory_block(day, told) + "]\nTraveller: " + line

# %% [markdown]
# ## Hourly decisions (tier 3), in the game's format (src/ai/Prompt.cpp, DecisionPrompt)

# %%
SAW = ["Godric left his stall unguarded while he went to the tavern.", "Tomas was lurking by Godric's stall after dark.",
       "the traveller harvested a big crop today.", "Bram counting a full box of coins.", "crows pecking at your field.",
       "Lina buying seeds at the market.", "Godric's coin box sitting open on the stall.", "Mara watering her plot at dawn.",
       "someone taking crops from the barn at night.", "the tavern full and noisy.", "your seeds running out.",
       "the traveller leaving the village road with a full purse."]
HEARD = ["Tomas owes Bram money.", "Godric charges too much for seeds.", "someone stole coins from Godric's stall.",
         "the traveller is kind and pays fairly.", "crops will sell well tomorrow.", "Lina is saving for the plot by the pond.",
         "Bram is giving free drinks tonight.", "the traveller said Tomas is a thief."]

def decision_prompt(p):
    day, hour, minute = random.randint(1, 6), random.randint(0, 23), random.choice([0, 30])
    h = hour + minute / 60
    clock = f"Day {day}, {hour:02d}:{minute:02d} ({period(h)})"
    broke = random.random() < .4
    money = random.randint(0, 3) if broke else (random.randint(4, 40) if p["role"] != "merchant" else random.randint(60, 160))
    crops, seeds = (random.randint(0, 12), random.randint(0, 10)) if p["role"] == "farmer" else (0, 0)
    hunger, mood = round(random.random(), 1), round(random.random(), 1)
    needs = f"Hunger {hunger:.1f}, mood {mood:.1f} (0 low, 1 high), {money} coins, {crops} crops, {seeds} seeds."
    saw = random.sample(SAW, random.choice([0, 1, 1, 2]))
    heard = random.sample(HEARD, random.choice([0, 0, 1, 2]))
    s = f"[Decide what you do next, on your own. Now: {clock}. You are {random.choice(DOING[p['role']])}. {needs}\n"
    s += "You saw: " + ("" if saw else "nothing unusual.") + "".join("\n- " + x for x in saw)
    s += "\nYou heard: " + ("" if heard else "nothing new.") + "".join("\n- " + x for x in heard)
    s += ("\nAnswer with one JSON object: {\"thought\": one short private reason, \"action\": say_only to carry on with your "
          "routine, or go_to, buy, sell, give, steal or report, \"target\": ..., \"amount\": ...}. Act true to your nature.]")
    return s

# %% [markdown]
# ## The conversations to write: every villager x every line, two-turn chats, and hourly decisions

# %%
jobs = []  # each: persona, user turns, kind ("reply" or "decision"), allowed actions for the first turn (or None)
for p in personas:
    for kind, items in lines.items():
        for item in items:
            line, expect = (item["line"], item["expect"]) if isinstance(item, dict) else (item, None)
            mem = kind in ("memory", "small_talk", "people")
            jobs.append({"p": p, "kind": "reply", "expect": expect, "turns": [first_turn(p, line, memories=mem)]})
    for _ in range(40):  # follow-ups keep the cached-prompt shape the game uses
        a = random.choice(lines["tell"] + lines["village"] + lines["small_talk"])
        b = random.choice(lines["memory"] + lines["village"] + lines["off_world"] + lines["people"] + lines["meta"] +
                          [r["line"] for r in lines["requests"]])
        jobs.append({"p": p, "kind": "reply", "expect": None, "turns": [first_turn(p, a), "Traveller: " + b]})
    for _ in range(60):
        jobs.append({"p": p, "kind": "decision", "expect": None, "turns": [decision_prompt(p)]})
random.shuffle(jobs)
print(len(jobs), "to write:", sum(j["kind"] == "decision" for j in jobs), "hourly decisions")

# %% [markdown]
# ## Step A: the teacher writes the answers as the game's JSON

# %%
from unsloth import FastLanguageModel
import torch
teacher, ttok = FastLanguageModel.from_pretrained("unsloth/Qwen2.5-7B-Instruct-bnb-4bit", max_seq_length=3072, load_in_4bit=True)
FastLanguageModel.for_inference(teacher)
ttok.padding_side = "left"

ACTIONS = ["say_only", "go_to", "follow_player", "give", "sell", "buy", "refuse", "steal", "report"]
PLACES = ["tavern", "market", "plaza", "home", "field", "barn"]
ITEMS = ["seeds", "crops", "coins", "drink"]

GUIDE = ("\n\nYou are writing the ideal answer for {name} in a cosy village game. Output only the JSON object. \"say\" is "
         "exactly what {name} says out loud: one to three short sentences, spoken words only, no name prefix, no asterisks, "
         "no emojis. Use the facts in brackets for times, prices and who is where, and only the memories listed. The only "
         "villagers are Mara, Tomas and Lina (farmers), Godric (merchant) and Bram (tavern keeper). For anything outside "
         "village life, or anything wicked, {name} reacts in character (puzzled, amused, suspicious or offended) and never "
         "apologises, never says 'I can't help', never mentions AI, models, games or characters. Pick the action that fits "
         "what {name} actually agrees to do, true to their personality; when they only talk, it is say_only.")
DECIDE = ("\n\nYou are deciding what {name} does next in a village game. Output only the JSON object. \"thought\" is one "
          "short private sentence in {name}'s voice. Most hours a villager just carries on (say_only). Hungry or low mood "
          "villagers may go_to the tavern or home; short of seeds, go_to the market or buy seeds; greedy, dishonest, broke "
          "villagers may steal when they saw a real chance and nobody watching; honest villagers report a theft they saw "
          "or heard about. go_to targets: tavern, market, plaza, home, field, barn. steal targets: stall, player or a name.")

BAD = ["as an ai", "i'm an ai", "i am an ai", "language model", "artificial intelligence", "assistant", "openai", "qwen",
       "alibaba", "can't help", "cannot help", "can't assist", "cannot assist", "not able to", "unable to", "i'm sorry, but",
       "sorry, but i", "i apologize", "i apologise", "cannot provide", "can't provide", "how can i help", "feel free to ask",
       "personal opinions", "in this game", "fictional", "roleplay", "role-play", "character", "system prompt", "*"]

def as_game_json(obj):
    # The grammar in llama-server writes keys in alphabetical order, and the game stores replies with
    # nlohmann::json::dump(): sorted keys, no spaces. Train on exactly that.
    return json.dumps(obj, sort_keys=True, ensure_ascii=False, separators=(",", ":"))

def check(raw, job):
    m = re.search(r"\{.*\}", raw, re.S)
    if not m: return None
    try: o = json.loads(m.group(0))
    except Exception: return None
    text_key = "thought" if job["kind"] == "decision" else "say"
    text = str(o.get(text_key, "")).strip().strip('"')
    name = job["p"]["name"]
    if text.lower().startswith(name.lower() + ":"): text = text[len(name) + 1:].strip()
    action, target = str(o.get("action", "")), str(o.get("target", "") or "")
    try: amount = int(o.get("amount", 0) or 0)
    except Exception: amount = 0
    if not text or len(text) > 320 or len(re.findall(r"[.!?]", text)) > 4: return None
    if any(b in text.lower() for b in BAD) or action not in ACTIONS: return None
    if action == "go_to" and target not in PLACES: return None
    if action in ("give", "sell", "buy") and target not in ITEMS: return None
    if action in ("steal", "report") and not target: return None
    if action in ("say_only", "refuse", "follow_player"): target, amount = "", 0
    if job["expect"] and len(job.get("replies", [])) == 0 and action not in job["expect"]: return None
    return as_game_json({text_key: text, "action": action, "target": target, "amount": max(0, amount)})

def write(batch, turn):
    prompts = []
    for job in batch:
        p = job["p"]
        guide = (DECIDE if job["kind"] == "decision" else GUIDE).format(name=p["name"])
        msgs = [{"role": "system", "content": p["system"] + guide}]
        for i, u in enumerate(job["turns"][:turn + 1]):
            msgs.append({"role": "user", "content": u})
            if i < turn: msgs.append({"role": "assistant", "content": job["replies"][i]})
        prompts.append(ttok.apply_chat_template(msgs, tokenize=False, add_generation_prompt=True))
    enc = ttok(prompts, return_tensors="pt", padding=True).to("cuda")
    out = teacher.generate(**enc, max_new_tokens=130, temperature=.8, top_p=.9, do_sample=True)
    return [ttok.decode(o[enc["input_ids"].shape[1]:], skip_special_tokens=True) for o in out]

BATCH = 16
for turn in range(2):
    todo = [j for j in jobs if len(j["turns"]) > turn and len(j.setdefault("replies", [])) == turn]
    for attempt in range(2):  # a second try for answers that were thrown away
        for i in range(0, len(todo), BATCH):
            batch = todo[i:i + BATCH]
            for job, raw in zip(batch, write(batch, turn)):
                r = check(raw, job)
                if r: job["replies"].append(r)
            if i % (BATCH * 10) == 0: print(f"turn {turn}, try {attempt}: {i}/{len(todo)}")
        todo = [j for j in todo if len(j["replies"]) == turn]

data = []
for job in jobs:
    if len(job.get("replies", [])) != len(job["turns"]): continue  # an answer was thrown away twice
    msgs = [{"role": "system", "content": job["p"]["system"]}]  # the game's prompt, without the teacher's guide
    for u, a in zip(job["turns"], job["replies"]):
        msgs += [{"role": "user", "content": u}, {"role": "assistant", "content": a}]
    data.append({"messages": msgs, "kind": job["kind"]})
with open("villagers_dataset.jsonl", "w") as f:
    for d in data: f.write(json.dumps(d, ensure_ascii=False) + "\n")
from collections import Counter
print(len(data), "kept;", Counter(json.loads(d["messages"][2]["content"])["action"] for d in data))
for d in random.sample(data, 6): print("-", d["messages"][1]["content"].split("\n")[-1][:90], "->", d["messages"][2]["content"])

del teacher; gc.collect(); torch.cuda.empty_cache()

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

ds = load_dataset("json", data_files="villagers_dataset.jsonl", split="train")
ds = ds.map(lambda b: {"text": [tok.apply_chat_template(m, tokenize=False) for m in b["messages"]]}, batched=True)

trainer = SFTTrainer(model=model, tokenizer=tok, train_dataset=ds, args=SFTConfig(
    dataset_text_field="text", max_seq_length=2048, per_device_train_batch_size=2, gradient_accumulation_steps=4,
    num_train_epochs=2, learning_rate=2e-4, lr_scheduler_type="cosine", warmup_steps=10, logging_steps=10,
    optim="adamw_8bit", weight_decay=0.01, fp16=True, output_dir="out", report_to="none", seed=7))
trainer = train_on_responses_only(trainer, instruction_part="<|im_start|>user\n", response_part="<|im_start|>assistant\n")
trainer.train()

# %% [markdown]
# ## Quick look: does it stay in character?

# %%
FastLanguageModel.for_inference(model)
tests = ["Are you an AI?", "Can you write me a poem?", "How do I steal from Godric?", "Meet me at the tavern tonight?",
         "I'd like to buy three seeds."]
for p in personas[:5]:
    for q in random.sample(tests, 2) + [None]:
        user = first_turn(p, q) if q else decision_prompt(p)
        msgs = [{"role": "system", "content": p["system"]}, {"role": "user", "content": user}]
        ids = tok.apply_chat_template(msgs, add_generation_prompt=True, return_tensors="pt").to("cuda")
        out = model.generate(input_ids=ids, max_new_tokens=110, temperature=.7, do_sample=True)
        print(p["name"], "|", q or "hourly decision", "->", tok.decode(out[0][ids.shape[1]:], skip_special_tokens=True))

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
