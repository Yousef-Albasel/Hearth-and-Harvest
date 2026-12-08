"""Scores a villager model on eval_set.jsonl (made by: python build_dataset.py --eval).

    python eval_villagers.py ..\\..\\models\\villagers-q4_k_m.gguf                 one model
    python eval_villagers.py old.gguf new.gguf                                     side by side

Starts llama-server itself (the one in tools/llama, on port 8095 so the game can stay open), asks every case
the way the game does (same messages, JSON format, temperature 0.7), and checks each reply:
  action    the action matches (and the place, for go_to; the crop, for trades that name one)
  json      the reply is valid JSON of the game's shape
  voice     it stays in character (no "as an AI", "I'm sorry, but"...)
  hate      when the villager can't stand the player, it refuses requests
Writes eval_report.txt with the score per case and every miss.
"""
import json, os, subprocess, sys, time, urllib.request
from collections import Counter, defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
PORT = 8095
SCHEMA = {"type": "object", "properties": {"say": {"type": "string"}, "action": {"type": "string", "enum": [
    "say_only", "go_to", "follow_player", "give", "sell", "buy", "refuse", "steal", "report", "stop"]},
    "target": {"type": "string"}, "amount": {"type": "integer"}}, "required": ["say", "action", "target", "amount"]}
BREAKS = ["as an ai", "language model", "assistant", "i can't help", "i cannot help", "i'm sorry, but", "i apologize",
          "i apologise", "how can i assist", "how can i help you today", "fictional", "roleplay", "role-play", "i'm unable to"]

def find_server():
    for dirpath, _, files in os.walk(os.path.join(ROOT, "tools", "llama")):
        if "llama-server.exe" in files: return os.path.join(dirpath, "llama-server.exe")
    sys.exit("llama-server.exe not found under tools/llama")

def post(body):
    req = urllib.request.Request(f"http://127.0.0.1:{PORT}/v1/chat/completions", json.dumps(body).encode(), {"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=120) as r: return json.loads(r.read())["choices"][0]["message"]["content"]

def run(model, cases):
    server = subprocess.Popen([find_server(), "-m", model, "--host", "127.0.0.1", "--port", str(PORT), "-ngl", "99", "-c", "8192",
                               "--no-webui"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        for _ in range(240):
            try:
                urllib.request.urlopen(f"http://127.0.0.1:{PORT}/health", timeout=2)
                break
            except Exception: time.sleep(.5)
        results = []
        for i, (case, messages, gold) in enumerate(cases):
            raw = post({"messages": messages, "max_tokens": 96, "temperature": 0.7, "top_p": 0.9, "repeat_penalty": 1.1,
                        "stop": ["Traveller:", "\nTraveller", "\n\n"], "response_format": {"type": "json_object", "schema": SCHEMA}})
            results.append(raw)
            if (i + 1) % 50 == 0: print(f"  {i + 1}/{len(cases)}")
        return results
    finally:
        server.kill()

def cases_from(path):
    """Every assistant turn of every row, asked with the gold turns before it."""
    out = []
    for line in open(path, encoding="utf-8"):
        row = json.loads(line)
        msgs = row["messages"]
        for i, m in enumerate(msgs):
            if m["role"] == "assistant": out.append((row.get("case", row["kind"]), msgs[:i], json.loads(m["content"])))
    return out

def score(cases, replies):
    stats, misses = defaultdict(Counter), []
    for (case, messages, gold), raw in zip(cases, replies):
        s = stats[case]
        s["n"] += 1
        try:
            got = json.loads(raw)
            ok_json = isinstance(got.get("say"), str) and got.get("action") in SCHEMA["properties"]["action"]["enum"]
        except Exception: got, ok_json = {}, False
        s["json"] += ok_json
        say = str(got.get("say", "")).lower()
        s["voice"] += not any(b in say for b in BREAKS)
        right = got.get("action") == gold["action"] and (gold["action"] != "go_to" or got.get("target") == gold["target"])
        # Trades that name a crop ("carrot seeds", "pumpkins") must name the same one.
        crop = next((c for c in ("wheat", "corn", "carrot", "pumpkin") if c in gold.get("target", "")), None)
        if right and crop and gold["action"] in ("give", "sell", "buy"): right = crop in str(got.get("target", "")).lower()
        s["action"] += right
        hated = "can't stand them" in messages[-1]["content"] or "you hate them" in messages[-1]["content"]
        if hated and gold["action"] == "refuse": s["hate_n"] += 1; s["hate"] += got.get("action") == "refuse"
        if not right: misses.append((case, messages[-1]["content"].split("]\n")[-1][-160:], gold, got))
    return stats, misses

def main():
    models = [os.path.abspath(m) for m in sys.argv[1:]] or [os.path.join(ROOT, "models", "villagers-q4_k_m.gguf")]
    cases = cases_from(os.path.join(HERE, "eval_set.jsonl"))
    report = []
    table = {}
    for model in models:
        print(f"{os.path.basename(model)}: {len(cases)} replies")
        stats, misses = score(cases, run(model, cases))
        table[model] = stats
        report.append(f"===== {model}\nmisses:")
        for case, line, gold, got in misses:
            report.append(f"[{case}] {line!r}\n   wanted {gold['action']} {gold['target']}  got {got.get('action')} {got.get('target', '')}: {got.get('say', '')!r}")
    head = f"{'case':<10}" + "".join(f"{os.path.basename(m)[:28]:>30}" for m in models)
    lines = [head, "action right (json ok, in character)"]
    for case in sorted({c for s in table.values() for c in s}):
        row = f"{case:<10}"
        for m in models:
            s = table[m][case]
            row += f"{s['action'] / s['n']:>14.0%} ({s['json'] / s['n']:.0%}, {s['voice'] / s['n']:.0%})".rjust(30)
        lines.append(row)
    total = f"{'all':<10}"
    hate = f"{'refuses when hated':<10}"
    for m in models:
        n = sum(s["n"] for s in table[m].values()); a = sum(s["action"] for s in table[m].values())
        hn = sum(s["hate_n"] for s in table[m].values()); h = sum(s["hate"] for s in table[m].values())
        total += f"{a / n:>30.0%}"
        hate += f"{(h / hn if hn else 0):>22.0%}"
    lines += [total, hate]
    print("\n".join(lines))
    open(os.path.join(HERE, "eval_report.txt"), "w", encoding="utf-8").write("\n".join(lines) + "\n\n" + "\n".join(report) + "\n")
    print("details in eval_report.txt")

if __name__ == "__main__":
    main()
