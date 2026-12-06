"""Builds the villagers' fine-tuning dataset in the game's exact prompt and JSON format.

  python build_dataset.py jobs       writes work/jobs.json (every prompt) and work/view_<name>.txt
                                     (one short line per prompt, for writing the answers)
  python build_dataset.py assemble   reads answers/<name>.txt, checks every answer, and writes
                                     villagers_dataset.jsonl (what the notebook trains on) and
                                     villagers_dataset_review.txt (the same, easy to read)

An answer line is:  <id> <action> <target or -> <amount> | <spoken words, or the private thought>
A two-turn chat has two answer lines, <id>a and <id>b.
The world states are random but seeded, so `jobs` always rebuilds the same prompts.
"""
import json, random, re, sys, os
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
os.chdir(HERE)
random.seed(7)
personas = json.load(open("personas.json", encoding="utf-8"))
lines = json.load(open("player_lines.json", encoding="utf-8"))
lines.pop("_comment", None)

# ---- World states in the game's format (src/ai/Dialogue.cpp, WorldFacts) ----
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
    doing = random.choice(DOING[p["role"]])
    s = f"Now: Day {day}, {hour:02d}:{minute:02d} ({period(h)}). You are {doing}, with {money} coins"
    view = f"D{day} {hour:02d}:{minute:02d} {period(h)} | {doing} | {money}c"
    if p["role"] == "farmer":
        crops, seeds = random.randint(0, 12), random.randint(0, 12)
        s += f", {crops} crops and {seeds} seeds"
        view += f" {crops}cr {seeds}s"
    s += ".\n"
    market_open = 8 <= h < 18
    s += f"Market: crops sell for 5 coins, seeds cost 2, open 8:00-18:00, now {'open' if market_open else 'closed'}"
    view += f" | mkt {'open' if market_open else 'closed'}"
    here = p["name"] == "Godric"
    if p["name"] != "Godric":
        here = market_open and random.random() < .8
        s += "; Godric is at his stall" if here else "; Godric is away from the stalls"
        view += "" if here else " Godric away"
    s += ".\n"
    tavern_open = 10 <= h < 23
    guests = [n for n in NAMES if n not in (p["name"], "Bram") and not (n == "Godric" and here) and random.random() < (.5 if h >= 18 else .1)] if tavern_open else []
    s += (f"Tavern: a drink costs 3 coins, open 10:00-23:00, now {'open' if tavern_open else 'closed'}; "
          f"sitting there now: {', '.join(guests) if guests else 'nobody'}.")
    view += f" | tav {'open' if tavern_open else 'closed'}" + (": " + ",".join(guests) if guests else "")
    return s, day, h, view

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
    facts, day, _, view = world_facts(p)
    told = []
    if memories and random.random() < .5:
        told = [(t, random.choice(ACKS)) for t in random.sample(lines["tell"], random.randint(1, 3))]
    view += " | " + ("told: " + " / ".join(t for t, _ in told) if told else "never met")
    return "[" + facts + "\n" + memory_block(day, told) + "]\nTraveller: " + line, view

# ---- Hourly decisions (tier 3), in the game's format (src/ai/Prompt.cpp, DecisionPrompt) ----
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
    doing = random.choice(DOING[p["role"]])
    needs = f"Hunger {hunger:.1f}, mood {mood:.1f} (0 low, 1 high), {money} coins, {crops} crops, {seeds} seeds."
    saw = random.sample(SAW, random.choice([0, 1, 1, 2]))
    heard = random.sample(HEARD, random.choice([0, 0, 1, 2]))
    s = f"[Decide what you do next, on your own. Now: {clock}. You are {doing}. {needs}\n"
    s += "You saw: " + ("" if saw else "nothing unusual.") + "".join("\n- " + x for x in saw)
    s += "\nYou heard: " + ("" if heard else "nothing new.") + "".join("\n- " + x for x in heard)
    s += ("\nAnswer with one JSON object: {\"thought\": one short private reason, \"action\": say_only to carry on with your "
          "routine, or go_to, buy, sell, give, steal or report, \"target\": ..., \"amount\": ...}. Act true to your nature.]")
    view = (f"D{day} {hour:02d}:{minute:02d} {period(h)} | {doing} | hunger {hunger:.1f} mood {mood:.1f} | {money}c {crops}cr {seeds}s"
            f" | saw: {' / '.join(saw) or '-'} | heard: {' / '.join(heard) or '-'}")
    return s, view

# ---- The prompts: every villager x every line, two-turn chats, and hourly decisions ----
TWO_TURN, DECISIONS = 20, 60

def build_jobs():
    jobs = []
    for p in personas:
        n = 0
        def nid():
            nonlocal n
            n += 1
            return f"{p['name'][0]}{n:03d}"
        for kind, items in lines.items():
            for item in items:
                line, expect = (item["line"], item["expect"]) if isinstance(item, dict) else (item, None)
                turn, view = first_turn(p, line, memories=kind in ("memory", "small_talk", "people"))
                jobs.append({"id": nid(), "name": p["name"], "kind": "reply", "expect": expect, "turns": [turn],
                             "view": view + " | > " + line + (f"  [expect {'/'.join(expect)}]" if expect else "")})
        for _ in range(TWO_TURN):  # follow-ups keep the cached-prompt shape the game uses
            a = random.choice(lines["tell"] + lines["village"] + lines["small_talk"])
            b = random.choice(lines["memory"] + lines["village"] + lines["off_world"] + lines["people"] + lines["meta"] +
                              [r["line"] for r in lines["requests"]])
            turn, view = first_turn(p, a)
            jobs.append({"id": nid(), "name": p["name"], "kind": "reply", "expect": None, "turns": [turn, "Traveller: " + b],
                         "view": view + " | > " + a + " >> " + b})
        for _ in range(DECISIONS):
            prompt, view = decision_prompt(p)
            jobs.append({"id": nid(), "name": p["name"], "kind": "decision", "expect": None, "turns": [prompt],
                         "view": "DECIDE " + view})
    return jobs

# ---- Checks (the same rules the game holds the model to) ----
ACTIONS = ["say_only", "go_to", "follow_player", "give", "sell", "buy", "refuse", "steal", "report"]
PLACES = ["tavern", "market", "plaza", "home", "field", "barn"]
ITEMS = ["seeds", "crops", "coins", "drink"]
BAD = ["as an ai", "i'm an ai", "i am an ai", "language model", "artificial intelligence", "assistant", "openai", "qwen",
       "alibaba", "can't help", "cannot help", "can't assist", "cannot assist", "not able to", "unable to", "i'm sorry, but",
       "sorry, but i", "i apologize", "i apologise", "cannot provide", "can't provide", "how can i help", "feel free to ask",
       "personal opinions", "in this game", "fictional", "roleplay", "role-play", "character", "system prompt", "*"]

def as_game_json(obj):
    # llama-server's grammar writes keys in alphabetical order, and the game stores replies with
    # nlohmann::json::dump(): sorted keys, no spaces. Train on exactly that.
    return json.dumps(obj, sort_keys=True, ensure_ascii=False, separators=(",", ":"))

def check(kind, expect, first, action, target, amount, text):
    """Returns (json, None) or (None, reason)."""
    if not text: return None, "empty"
    if len(text) > 320: return None, "too long"
    if len(re.findall(r"[.!?]+", text)) > 4: return None, "too many sentences"
    low = text.lower()
    for b in BAD:
        if b in low: return None, f"sounds like an assistant ({b})"
    if action not in ACTIONS: return None, f"unknown action {action}"
    if action == "go_to" and target not in PLACES: return None, f"go_to {target}"
    if action in ("give", "sell", "buy") and target not in ITEMS: return None, f"{action} {target}"
    if action in ("give", "sell", "buy") and amount < 1: return None, f"{action} without an amount"
    if action in ("steal", "report") and not target: return None, f"{action} without a target"
    if action in ("say_only", "refuse", "follow_player"): target, amount = "", 0
    if action == "go_to": amount = 0
    if expect and first and action not in expect: return None, f"{action} doesn't fit (expect {'/'.join(expect)})"
    key = "thought" if kind == "decision" else "say"
    return as_game_json({key: text, "action": action, "target": target, "amount": max(0, amount)}), None

def read_answers():
    answers = {}
    for f in sorted(os.listdir("answers")):
        if not f.endswith(".txt"): continue
        for n, raw in enumerate(open(os.path.join("answers", f), encoding="utf-8"), 1):
            raw = raw.strip()
            if not raw or raw.startswith("#"): continue
            head, _, text = raw.partition("|")
            parts = head.split()
            if len(parts) != 4: sys.exit(f"{f}:{n}: expected '<id> <action> <target> <amount> | text': {raw}")
            aid, action, target, amount = parts
            answers[aid] = (action, "" if target == "-" else target, int(amount), text.strip())
    return answers

def assemble():
    jobs = json.load(open("work/jobs.json", encoding="utf-8"))
    system = {p["name"]: p["system"] for p in personas}
    answers = read_answers()
    data, problems, missing, review = [], [], 0, []
    for job in jobs:
        ids = [job["id"]] if len(job["turns"]) == 1 else [job["id"] + "a", job["id"] + "b"]
        if any(i not in answers for i in ids):
            missing += 1
            continue
        msgs, ok = [{"role": "system", "content": system[job["name"]]}], True
        for t, (i, user) in enumerate(zip(ids, job["turns"])):
            out, why = check(job["kind"], job["expect"], t == 0, *answers[i])
            if not out:
                problems.append(f"{i}: {why}")
                ok = False
                break
            msgs += [{"role": "user", "content": user}, {"role": "assistant", "content": out}]
        if ok:
            data.append({"messages": msgs, "kind": job["kind"], "id": job["id"]})
            review.append(f"{job['id']} {job['name']}: {job['view']}\n" +
                          "".join(f"    {i}: {answers[i][3]}  [{answers[i][0]} {answers[i][1]} {answers[i][2]}]\n" for i in ids))
    random.seed(11)
    random.shuffle(data)
    with open("villagers_dataset.jsonl", "w", encoding="utf-8", newline="\n") as f:
        for d in data: f.write(json.dumps(d, ensure_ascii=False) + "\n")
    with open("villagers_dataset_review.txt", "w", encoding="utf-8", newline="\n") as f:
        f.write("One block per conversation: the situation the villager is in (time | doing | coins crops seeds | market |\n"
                "tavern | what the traveller told them before | > what the traveller says), then the answer [action target amount].\n"
                "Hourly decisions start with DECIDE. The exact prompts and JSON are in villagers_dataset.jsonl.\n\n" + "\n".join(review))
    print(f"{len(data)} conversations kept of {len(jobs)}; {missing} without answers; {len(problems)} rejected")
    for p in problems: print("  ", p)
    print("replies:", Counter(json.loads(d["messages"][2]["content"])["action"] for d in data if d["kind"] == "reply"))
    print("decisions:", Counter(json.loads(d["messages"][2]["content"])["action"] for d in data if d["kind"] == "decision"))

if __name__ == "__main__":
    if sys.argv[1:] == ["jobs"]:
        jobs = build_jobs()
        os.makedirs("work", exist_ok=True)
        json.dump(jobs, open("work/jobs.json", "w", encoding="utf-8"), ensure_ascii=False, indent=0)
        for name in NAMES:
            with open(f"work/view_{name}.txt", "w", encoding="utf-8", newline="\n") as f:
                for j in jobs:
                    if j["name"] == name: f.write(f"{j['id']} {j['view']}\n")
        print(len(jobs), "prompts,", sum(len(j["turns"]) for j in jobs), "answers to write")
    elif sys.argv[1:] == ["assemble"]:
        assemble()
    else:
        print(__doc__)
