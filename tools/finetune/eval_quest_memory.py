"""Checks the two things the villager model does for requests and memories, on the real model:

    python eval_quest_memory.py ..\\..\\models\\villagers-q4_k_m.gguf

  intent   sorting the player's words about a taken request (give / not_yet / never / ask / other) with the
           exact few-shot prompt of ai::QuestIntentPrompt (src/ai/Prompt.cpp; keep SHOTS in step with it).
           A wrong "never" matters most: said twice it calls the request off.
  deed     a villager asked about something the player did for them ("who scared the crows out of your
           fields?") must say it was the player, not itself. Asked the old way (before Dec 2026) and the new
           way (src/ai/Dialogue.cpp PlayerMemoryLines + the reminder after the player's line).
Starts llama-server like eval_villagers.py (tools/llama, port 8095, so the game can stay open).
"""
import json, os, re, subprocess, sys, time, urllib.request
from eval_villagers import find_server, PORT, SCHEMA

HERE = os.path.dirname(os.path.abspath(__file__))
INTENT_SCHEMA = {"type": "object", "properties": {"intent": {"type": "string", "enum": ["give", "not_yet", "never", "ask", "other"]}},
                 "required": ["intent"]}
SYSTEM = ("You sort what the traveller says to a villager who asked them to bring something. Labels: give (they hand it over "
          "right now), not_yet (they don't have it yet, or will bring it later), never (they won't bring it at all), ask (a "
          "question about the request), other (anything else).")
SHOTS = [("3 carrots", "", "here, the carrots you wanted", "give"), ("3 carrots", "", "I don't have the carrots yet", "not_yet"),
         ("2 wheat", "", "I'll bring the wheat tomorrow", "not_yet"), ("3 carrots", "", "sorry, I won't get you any carrots", "never"),
         ("3 carrots", "", "how many carrots was it?", "ask"), ("2 wheat", "", "good morning!", "other"),
         ("4 carrot seeds", "", "take these, as promised", "give"), ("2 wheat", "", "my wheat isn't ready yet", "not_yet"),
         ("3 carrots", "", "find someone else for that", "never"), ("2 wheat", "", "who fixed your fence?", "other"),
         ("2 wheat", "", "do you still want the wheat?", "ask"), ("3 carrots", "", "I love carrots", "other"),
         ("2 wheat", "Did you bring my wheat?", "yes", "give"), ("3 carrots", "", "sorry, not yet", "not_yet"),
         ("2 wheat", "", "I haven't got any wheat", "not_yet"), ("3 carrots", "", "they're not ripe, give me time", "not_yet"),
         ("3 carrots", "", "I'm not doing it, forget the carrots", "never"), ("2 wheat", "Have you got my wheat, then?", "no, not yet", "not_yet")]
INTENT_CASES = [
    ("here they are, 4 pumpkins", "", "give"), ("I brought your pumpkins", "", "give"), ("got them! take them", "", "give"), ("there you go", "", "give"),
    ("as you asked, fresh pumpkins", "", "give"), ("you wanted pumpkins right? here", "", "give"), ("I have the pumpkins now", "", "give"),
    ("yep", "Did you bring my pumpkins, dearie?", "give"),
    ("not yet sorry", "", "not_yet"), ("I'll bring them later", "", "not_yet"), ("they're still growing", "", "not_yet"), ("tomorrow maybe", "", "not_yet"),
    ("I didn't get them yet", "", "not_yet"), ("I don't have any pumpkins", "", "not_yet"), ("working on it", "", "not_yet"),
    ("nope", "Did you bring my pumpkins, dearie?", "not_yet"),
    ("I can't do it, sorry", "", "never"), ("ask someone else", "", "never"), ("I won't bring your pumpkins", "", "never"),
    ("forget it, I'm not doing it", "", "never"), ("I changed my mind about the pumpkins", "", "never"),
    ("how many did you want?", "", "ask"), ("what was it you needed?", "", "ask"), ("still want those pumpkins?", "", "ask"), ("what will you pay me?", "", "ask"),
    ("hello edda", "", "other"), ("who chased the foxes?", "", "other"), ("is the market open?", "", "other"), ("I love pumpkins", "", "other"),
    ("what's your favourite crop", "", "other"), ("nice weather", "", "other"), ("who scared the crows out of your fields", "", "other")]

def intent_messages(goods, asked, said):
    user = lambda g, a, s: "Request: " + g + "\n" + ("Villager: " + a + "\n" if a else "") + "Traveller: " + s
    m = [{"role": "system", "content": SYSTEM}]
    for g, a, s, label in SHOTS:
        m += [{"role": "user", "content": user(g, a, s)}, {"role": "assistant", "content": json.dumps({"intent": label}, separators=(",", ":"))}]
    return m + [{"role": "user", "content": user(goods, asked, said)}]

FACTS = ("Now: Day 4, 18:10 (evening). You are resting on the plaza bench, with 41 coins; you grow wheat and have 6 wheat and 4 wheat seeds.\n"
         "Market: the merchant pays wheat 3, corn 5, carrots 7, pumpkins 12 coins each and sells carrot seeds (3 each) and pumpkin seeds (5 each) "
         "today; open 8:00-18:00, now closed; Godric is away from the stalls.\nTavern: a drink costs 3 coins, open 10:00-23:00, now open; sitting there now: Bram.")
HEADER = "Your earlier talks and dealings with this traveller (the person in front of you; speak to them as 'you'):\n"
NOTE = "\n(What the traveller did, they did, not you: speak of it to them as 'you'.)"
QUESTIONS = ["who scared the crows out of your fields", "do you know who chased the crows off your field?", "who kept the foxes off your wheat?"]
DEED_STYLES = {
    "old": lambda q: ("[You recall from your talks with the traveller:\n- Day 4 afternoon: the traveller chased the crows and foxes off your field\n"
                      "- Day 3 evening: the traveller chased the crows and foxes off your field\n]\nTraveller: " + q),
    "new": lambda q: ("[" + HEADER + "- Day 4 afternoon and Day 3 evening: the traveller chased the crows and foxes off your field "
                      "(the traveller did this, not you)\n]\nTraveller: " + q + NOTE),
}
CREDIT = re.compile(r"\b(you did|it was you|that was you|was you|you chased|you scared|thanks to you|thank you|bless you|you kept)\b", re.I)
CLAIM = re.compile(r"(^\W*me\b|\bi did\b|\bi chased|\bi scared|\bi've chased|\bi kept|\bit was me\b|\bthat was me\b)", re.I)

def post(body):
    req = urllib.request.Request(f"http://127.0.0.1:{PORT}/v1/chat/completions", json.dumps(body).encode(), {"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=120) as r: return json.loads(r.read())["choices"][0]["message"]["content"]

def main():
    model = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "models", "villagers-q4_k_m.gguf"))
    samples = int(sys.argv[2]) if len(sys.argv) > 2 else 10
    edda = next(p["system"] for p in json.load(open(os.path.join(HERE, "personas.json"), encoding="utf-8")) if p["name"] == "Edda")
    server = subprocess.Popen([find_server(), "-m", model, "--host", "127.0.0.1", "--port", str(PORT), "-ngl", "99", "-c", "8192", "--no-webui"],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        for _ in range(240):
            try: urllib.request.urlopen(f"http://127.0.0.1:{PORT}/health", timeout=2); break
            except Exception: time.sleep(.5)
        print(f"== intent ({len(INTENT_CASES)} lines, request: 4 pumpkins)")
        right, wrong_never = 0, 0
        for said, asked, want in INTENT_CASES:
            raw = post({"messages": intent_messages("4 pumpkins", asked, said), "max_tokens": 12, "temperature": 0,
                        "response_format": {"type": "json_object", "schema": INTENT_SCHEMA}})
            try: got = json.loads(raw).get("intent", "other")
            except Exception: got = "other"
            right += got == want
            wrong_never += got == "never" and want != "never"
            if got != want: print(f"   {said!r:42} got {got:8} wanted {want}")
        print(f"   {right}/{len(INTENT_CASES)} right, {wrong_never} wrongly 'never'")
        first = ("[" + FACTS + "\nHow you feel about the traveller: you like them.\n" + HEADER +
                 "- Day 3 morning: the traveller told you \"good morning Edda\" and you answered \"Morning, dearie! The dew is heavy today.\"\n]\n"
                 "Traveller: hello edda, how are you")
        hello = '{"action":"say_only","amount":0,"say":"Oh, dearie, my old knees ache but the wheat is coming up fine.","target":""}'
        for style, turn in DEED_STYLES.items():
            credit = claim = total = 0
            print(f"== deed, {style} prompt ({samples} samples per question)")
            for q in QUESTIONS:
                for _ in range(samples):
                    msgs = [{"role": "system", "content": edda}, {"role": "user", "content": first}, {"role": "assistant", "content": hello},
                            {"role": "user", "content": turn(q)}]
                    raw = post({"messages": msgs, "max_tokens": 64, "temperature": 0.7, "top_p": 0.9, "repeat_penalty": 1.1,
                                "stop": ["Traveller:", "\nTraveller", "\n\n"], "response_format": {"type": "json_object", "schema": SCHEMA}})
                    try: say = json.loads(raw).get("say", "")
                    except Exception: say = raw
                    c, m = bool(CREDIT.search(say)), bool(CLAIM.search(say))
                    credit += c and not m; claim += m; total += 1
                    print(f"   {'CREDIT' if c and not m else 'CLAIM ' if m else '  ?   '} {say}")
            print(f"   {style}: credits the traveller {credit}/{total}, claims it {claim}/{total}")
    finally:
        server.kill()

if __name__ == "__main__":
    main()
