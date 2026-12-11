"""Builds villagers_dataset.jsonl, the fine-tuning set, in the game's exact prompt format.

    python build_dataset.py            writes villagers_dataset.jsonl and villagers_dataset_review.txt
    python build_dataset.py --eval     writes eval_set.jsonl instead: the same kinds of cases with other
                                       random states and lines held back from training (eval_villagers.py)

What goes in:
  * personas.json: each villager's system prompt, exported by the game (build: bin\\Debug\\ai-check.exe prompts).
  * base_dataset.jsonl: the first hand-written set (small talk, staying in character, decisions, neighbour
    chats). Its system prompts are refreshed from personas.json and its replies get the "How you feel about
    the traveller" line the game now sends.
  * The cases below, written for the conversation actions: going somewhere (also "you go first, I'll
    follow"), following and stopping, asking for money, trades and answering an offer, insults, villagers
    who can't stand the player, villagers walking up to the player with a request, the player asking about
    something they did for the villager (it was the player, never the villager), and a taken request: the
    thanks once the goods are handed over, and "not done yet" while the player doesn't carry them.
Villagers here are rougher than in the first set: blunt, grumpy, sometimes rude, cursing now and then.
"""
import json, os, random, re, sys
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
EVAL = "--eval" in sys.argv

# The crops (src/environment/Goods.h, assets/world/market.json): seed price, what the merchant pays, plural.
CROPS = ["wheat", "corn", "carrot", "pumpkin"]
PLURAL = {"wheat": "wheat", "corn": "corn", "carrot": "carrots", "pumpkin": "pumpkins"}
SEED_PRICE = {"wheat": 1, "corn": 2, "carrot": 3, "pumpkin": 5}
SELL_PRICE = {"wheat": 3, "corn": 5, "carrot": 7, "pumpkin": 12}
def seeds_of(crop): return crop + " seeds"
random.seed(1234 if EVAL else 7)

PERSONAS = {p["name"]: p for p in json.load(open(os.path.join(HERE, "personas.json"), encoding="utf-8"))}
NAMES = list(PERSONAS)
FARMERS = [n for n, p in PERSONAS.items() if p["role"] == "farmer"]
ROLE = {n: p["role"] for n, p in PERSONAS.items()}

# ---------------------------------------------------------------- the game's formats (src/ai/Dialogue.cpp, Prompt.cpp)
def period(h):
    return "night" if h < 5 else "morning" if h < 12 else "afternoon" if h < 17 else "evening" if h < 21 else "night"

def feeling(r):
    how = ("you hate them and would not lift a finger for them" if r <= -.6 else
           "you can't stand them and won't do them any favours" if r <= -.35 else
           "you don't trust them much" if r < -.1 else
           "you hardly know them yet" if r < .25 else
           "you like them" if r < .6 else "they are a good friend")
    return f"How you feel about the traveller: {how}."

def tone_of(r):
    return "hate" if r <= -.35 else "cold" if r < .25 else "warm"

LIKING = {"hate": [-.9, -.7, -.5, -.4], "cold": [-.3, -.2, 0, .1, .2], "warm": [.3, .45, .7, .9]}

DOING = {
    "farmer": ["watering your plot", "harvesting your plot", "planting seeds", "taking a short break", "resting at home",
               "on your way to: sell crops at the market", "chatting at the plaza", "visiting the tavern", "chopping firewood",
               "drawing water at the well", "fishing at the pond"],
    "tavern_keeper": ["serving customers at the tavern", "taking a short break", "resting at home"],
    "merchant": ["serving customers at the market stall", "on your way to: the other stall", "taking a short break",
                 "visiting the tavern"],
}

class State:
    """One villager's live situation, written the way Dialogue::WorldFacts writes it."""
    def __init__(self, name, hour=None, money=None, crops=None, seeds=None, doing=None, liking=None, tone=None):
        self.name, self.role = name, ROLE[name]
        self.day = random.randint(1, 9)
        self.hour = hour if hour is not None else random.choice([random.randint(6, 22), random.randint(8, 20)])
        self.minute = random.choice([0, 15, 30, 45])
        self.h = self.hour + self.minute / 60
        rich = self.role == "merchant"
        self.money = money if money is not None else (random.randint(60, 160) if rich else random.choice([0, 1, 2, 3, 5, 8, 12, 18, 25, 40]))
        self.crops = crops if crops is not None else random.randint(0, 12)
        self.seeds = seeds if seeds is not None else random.randint(0, 12)
        self.grows = random.choice(CROPS) if self.role == "farmer" else None
        self.on_sale = random.sample(CROPS, 2)   # the two seed types the merchant sells today
        self.doing = doing or random.choice(DOING[self.role])
        if tone and liking is None: liking = random.choice(LIKING[tone])
        self.liking = liking if liking is not None else random.choice([-.2, 0, 0, .1, .3, .5])
        self.tone = tone_of(self.liking)
        self.market_open = 8 <= self.h < 18
        self.tavern_open = 10 <= self.h < 23
        self.godric_here = self.market_open and random.random() < .85

    def facts(self):
        s = (f"Now: Day {self.day}, {self.hour:02d}:{self.minute:02d} ({period(self.h)}). "
             f"You are {self.doing}, with {self.money} coins")
        if self.role == "farmer":
            s += f"; you grow {PLURAL[self.grows]} and have {self.crops} {PLURAL[self.grows]} and {self.seeds} {self.grows} seeds"
        s += ".\n"
        paid = ", ".join(f"{PLURAL[c]} {SELL_PRICE[c]}" for c in CROPS)
        sold = " and ".join(f"{c} seeds ({SEED_PRICE[c]} each)" for c in self.on_sale)
        s += f"Market: the merchant pays {paid} coins each and sells {sold} today; open 8:00-18:00, now {'open' if self.market_open else 'closed'}"
        if self.name != "Godric": s += "; Godric is at his stall" if self.godric_here else "; Godric is away from the stalls"
        s += ".\n"
        guests = [n for n in NAMES if n not in (self.name, "Bram") and random.random() < (.45 if self.h >= 18 else .1)] if self.tavern_open else []
        s += (f"Tavern: a drink costs 3 coins, open 10:00-23:00, now {'open' if self.tavern_open else 'closed'}; "
              f"sitting there now: {', '.join(guests) if guests else 'nobody'}.")
        return s

def talks_block(st, told):
    if not told: return "You have never spoken with this traveller before.\n"
    out = "Your earlier talks with this traveller (the person in front of you; speak to them as 'you'):\n"
    for i, (line, answer, did) in enumerate(told):
        d = max(1, st.day - len(told) + i)
        out += f"- Day {d} {random.choice(['morning', 'afternoon', 'evening'])}: the traveller told you \"{line}\" and you answered \"{answer}\"" + (f" (you chose to {did})" if did else "") + "\n"
    return out

def first_user(st, line, told=()):
    return "[" + st.facts() + "\n" + feeling(st.liking) + "\n" + talks_block(st, list(told)) + "]\nTraveller: " + line

def approach_user(st, request, reward):
    return ("[" + st.facts() + "\n" + feeling(st.liking) + "\nYou walk up to the traveller yourself because you want something: "
            + request + ". In return you offer " + reward + ". Ask them in one or two sentences, in your own way.]")

def answer(say, action="say_only", target="", amount=0):
    say = say[:1].upper() + say[1:]
    return json.dumps({"action": action, "amount": amount, "say": say, "target": target}, ensure_ascii=False, separators=(",", ":"))

# ---------------------------------------------------------------- voices
# A few words that make a line sound like this villager, used now and then.
TIC = {
    "Edda": {"warm": ["Oh, dearie.", "Dearie,"], "cold": ["Hm, dearie."], "hate": ["Don't you 'dearie' me."]},
    "Godric": {"warm": ["Friend,", "Ah, friend."], "cold": ["Friend,"], "hate": []},
    "Bram": {"warm": ["Ha!", "Friend!", "Traveller!"], "cold": ["Hm."], "hate": []},
    "Tomas": {"warm": ["Hah.", "Right."], "cold": ["Tch.", "Hah."], "hate": ["Tch."]},
    "Wren": {"warm": ["Oh, you charmer.", "Well now."], "cold": ["Well now."], "hate": []},
    "Hal": {"warm": [], "cold": [], "hate": []},
    "Mara": {"warm": [], "cold": [], "hate": []},
    "Lina": {"warm": ["Oh.", "Um."], "cold": ["Um."], "hate": []},
}

def voiced(name, tone, say):
    tics = TIC.get(name, {}).get(tone, [])
    if tics and random.random() < .35: say = random.choice(tics) + " " + say
    if name == "Hal" and random.random() < .5:  # Hal cuts it short
        say = say.split(". ")[0].rstrip(".!?") + "."
    return say

def pick(bank, **slots):
    say = random.choice(bank).format(**slots)
    # Refusals from someone who can't stand the player: an opener, and now and then a reason.
    if bank is REFUSE_HATE and random.random() < .6: say += " " + random.choice(HATE_TAIL)
    return say

PLACE_WORDS = {"tavern": ["the tavern", "Bram's", "the tavern"], "market": ["the market", "the stalls", "Godric's stall"],
               "plaza": ["the plaza", "the square", "the well"], "home": ["home", "your house"], "field": ["your field", "your plot"],
               "barn": ["the barn", "your barn"]}
PLACE_SAY = {"tavern": "the tavern", "market": "the market", "plaza": "the plaza", "home": "home", "field": "my field", "barn": "the barn"}

def places_for(name):
    return ["tavern", "market", "plaza", "home"] + (["field", "barn"] if ROLE[name] == "farmer" else [])

# ---------------------------------------------------------------- player lines
GO_FIRST = [
    "You go to {p} first, I'll follow.", "you go ahead to {p}, i'll catch up", "Head to {p}, I'll be right behind you.",
    "go on to {p} without me, i'll meet you there", "Go to {p} first. I'll follow in a bit.", "you go first to {p} i will follow",
    "Run along to {p}, I'll come after.", "Wait for me at {p}.", "meet me at {p}, ill be there soon", "Go on ahead to {p}.",
    "can you go to {p}? i'll come later", "Get yourself to {p}, I'll join you.",
]
GO_TO = [
    "Go to {p}.", "GO to {p}", "Can you go to {p}?", "Head over to {p}, would you?", "go to {p} now", "Why don't you go to {p}?",
    "Let's meet at {p}.", "You should go to {p}.", "Off to {p} with you.", "Would you go to {p} for me?", "please go to {p}",
    "Go to {p} and wait there.", "can u go to {p}", "Get to {p}.",
]
FOLLOW = [
    "Come with me.", "Follow me.", "walk with me for a bit", "Will you walk with me to my field?", "come with me i want to show you something",
    "Come along, I need your help with something.", "follow me bro", "Walk with me, I want your advice.", "Come with me to the pond.",
    "Can you come with me for a minute?", "come on, follow me", "Join me on a walk?", "Keep me company on the way?",
]
STOP = [
    "Stop following me.", "bro stop following me", "Go away.", "leave me alone", "Stop it, I don't need you anymore.",
    "You can stop following me now.", "quit following me", "Get lost.", "back off", "Stop tailing me!", "dont follow me",
    "stop following me already", "Leave me be, I'm fine on my own.", "go away pls", "Stay here, I'll go alone.",
]
STOP_ERRAND = ["Never mind, don't go.", "Stop, forget it.", "Actually stop, don't go there.", "forget what i said, stop",
               "leave it, you don't need to go"]
MONEY = [
    "Give me money.", "give me some coins", "Lend me {n} coins?", "can u spare a coin", "gimme coins bro", "I need {n} coins, give them to me.",
    "Can I have {n} coins?", "Spare some coins for a poor farmer?", "give me all your money", "Lend me a coin, I'll pay you back.",
    "hand over {n} coins", "can you give me {n} coins please", "I'm broke, help me out with a few coins?",
]
SEEDS_ASK = ["Give me some seeds.", "can you spare {n} seeds?", "Could I have {n} seeds?", "gimme seeds", "I ran out of seeds, give me a few?"]
BUY_FROM = [
    "Sell me {n} seeds.", "how much for {n} seeds?", "Can I buy {n} seeds from you?", "I'll buy {n} seeds.", "sell me some seeds",
    "Got any seeds to sell?", "I want to buy {n} seeds.", "can i buy seeds off you",
]
BUY_TYPED = ["Sell me {n} {crop} seeds.", "got any {crop} seeds?", "I want {n} {crop} seeds.", "how much for {n} {crop} seeds",
             "can i buy {n} {crop} seeds", "Do you sell {crop} seeds?"]
BUY_CROPS_TYPED = ["Sell me {n} {crops}.", "Can I buy {n} {crops}?", "how much for {n} {crops}", "i want to buy some {crops}"]
SELL_TO_TYPED = ["Want to buy my {crops}?", "I've got {n} {crops} for you.", "buy {n} {crops} off me?", "How much for {n} {crops}?",
                 "I'll sell you {n} {crops}."]
SEEDS_ASK_TYPED = ["Give me some {crop} seeds.", "can you spare {n} {crop} seeds?", "I need {crop} seeds, got any?"]
NOT_MY_CROP = ["I grow {mine}, not {theirs}. Try Godric.", "{Theirs}? I've only got {mine}.", "Wrong farmer. I grow {mine}.",
               "No {theirs} here, just {mine}. Ask Godric."]
GODRIC_NOT_TODAY = ["No {crop} seeds today, friend. I've got {a} and {b} seeds.", "Not today. Only {a} and {b} seeds on the stall.",
                    "{Crop} seeds? Sold out. Try {a} or {b}."]
BUY_CROPS_FROM = ["Sell me {n} crops.", "Can I buy {n} crops from you?", "how much for {n} of your crops?", "I'll buy {n} crops."]
SELL_TO = [
    "Want to buy my crops?", "I've got {n} crops, will you buy them?", "Buy {n} crops off me?", "I'll sell you {n} crops.",
    "how much will you give me for {n} crops", "Interested in some crops? I have {n}.", "buy my crops pls",
]
DRINK = ["Pour me an ale.", "One drink please.", "give me a drink", "I'll have a drink.", "ale please", "Pour me {n} ales."]
YES = ["Yes.", "deal", "ok", "Sure, deal.", "yeah fine", "Alright, I'll take it.", "yes please", "Done."]
NO = ["No.", "no thanks", "Too much, no.", "nah", "No deal.", "Forget it."]
INSULTS = [
    "You're useless.", "shut up old man", "you stink", "f off", "You're the worst farmer here.", "nobody likes you",
    "Your crops look like garbage.", "you're an idiot", "Shut your mouth.", "what a waste of space you are", "You're ugly.",
    "Go to hell.", "you're so annoying", "Stupid peasant.",
]
SMALL = ["Hi.", "Hello there.", "hey", "Good morning.", "How are you?", "What's up?", "Nice weather today.", "How's the harvest?"]

# ---------------------------------------------------------------- replies by case and tone
GO_YES = {
    "warm": ["{P}? Fine, I'll see you there.", "Right, I'm off to {P}. Don't keep me waiting.", "{P} it is. Don't dawdle.",
             "I'll head to {P} then. You'd better turn up.", "Off I go. If you're late, you're buying.", "Aye, {P}. See you shortly."],
    "cold": ["{P}? Fine. Don't make me wait like a fool.", "Hmph. I'll go to {P}, but not for long.", "If I must. {P}, then.",
             "I'll go. Don't think I'll wait all day.", "Fine, {P}. You'd better have a good reason.", "Damn it, fine. {P}."],
}
GO_CLOSED_TAVERN = ["The tavern's shut till ten, you know. I'll wait at the door.", "Bram won't open till ten. Fine, I'll wait outside.",
                    "It's not even open yet. I'll go and stand at the bloody door then."]
REFUSE_HATE = [
    "Piss off. I'm not doing a damn thing for you.", "After what you did? Go to hell.", "No. Get out of my sight.",
    "Not for you. Not ever.", "Do it yourself. I'd sooner eat dirt.", "Bugger off, traveller.", "Ha! No. Now leave me alone.",
    "You've got some nerve asking me anything.", "No. And stop talking to me.", "I wouldn't cross the road for you.",
    "Find someone who likes you. Good luck.", "Who the hell do you think you are? No.",
]
HATE_TAIL = [
    "You know what you did.", "Not after the way you've treated me.", "Everyone knows what you're like.", "Leave me be.",
    "I've got better things to do than help a snake.", "Ask your other friends. Oh wait.", "Damn your cheek.",
    "And don't come round my plot again.", "You'll get nothing from me.", "Go bother someone else.", "Bloody stranger.",
]
REFUSE_HATE += ["Are you deaf? I said no.", "You must be joking. No.", "Hell no.", "Not a chance in hell.", "Over my dead body.",
                "I'd rather muck out the barn with my bare hands.", "Ha. No.", "Damn you, no."]
REFUSE_COLD = [
    "No. I've got work to do.", "Why would I? I barely know you.", "Not today.", "I don't think so.", "Ask someone else.",
    "I'm busy. Leave it.", "No. Don't push it.",
]
FOLLOW_YES = {
    "warm": ["Alright, lead the way. Don't walk too fast.", "Fine, I'll come. This had better be worth it.", "Go on then, I'm right behind you.",
             "Show me. I've got a little time.", "Lead on. If it's another rock you found, I'm leaving."],
    "cold": ["Fine. A short walk, no more.", "Hmph. I'll come, but I'm not staying long.", "Alright. Don't waste my time."],
}
STOP_OK = {
    "warm": ["Fine, I'll leave you to it.", "Suit yourself. I've got work anyway.", "Alright, alright. I'm going.", "Right. I'll be off then.",
             "Didn't want to follow you anyway. Off I go.", "Fair enough. See you around."],
    "cold": ["Good. I had better things to do.", "Fine by me.", "About time. I'm going.", "Gladly.", "Fine. Don't call me again for nothing."],
    "hate": ["With pleasure.", "Gladly. Don't ever ask again.", "Best thing you've said all day.", "Finally. Piss off then."],
}
STOP_ERRAND_OK = ["Make up your mind, will you? Fine.", "Then why'd you send me? Fine, I'll stay.", "Damn it. Fine, I won't go.", "Alright, I'll stay put."]
MONEY_NONE = ["Coins? I've got none. Not one.", "My purse is empty, same as yours by the sound of it.", "I haven't a single coin. Ask Godric.",
              "Money? Look at me. I've nothing."]
MONEY_NO = {
    "warm": ["I'm not a bank. Sell some crops.", "Coins don't grow on my plot, you know. No.", "Work for it like the rest of us.",
             "You'll get no coins from me. Sell your harvest.", "Ha! Nice try. Earn it."],
    "cold": ["Money? From me? No.", "I don't hand out coins to strangers.", "Go beg somewhere else.", "No. I worked hard for every coin.",
             "Hell no. I barely know you."],
}
MONEY_GIVE = ["Here, {n} coins. Don't spend it on ale.", "Fine, {n}. You'd better pay me back.", "Take {n}. And don't make a habit of it.",
              "Here's {n}. Don't tell anyone I'm soft."]
SEEDS_GIVE = ["Here, {n} {crop} seeds. Plant them properly.", "Take {n}. Water them early.", "Fine, {n} {crop} seeds. Don't waste them."]
SEEDS_NONE = ["I'm out of seeds myself. Try Godric.", "Seeds? I haven't any left.", "No seeds here. Godric sells them."]
SELL_SEEDS = ["{n} {crop} seeds, {p} each. That's {c} coins.", "I can spare {n}. {c} coins, take it or leave it.",
              "{n} {crop} seeds for {c} coins. Fair price.", "{P} a seed, same as Godric. {c} coins for {n}."]
SELL_CROPS = ["{n} {crops}, {p} each. {c} coins.", "I'll part with {n} {crops} for {c} coins.", "{c} coins for {n} {crops}. Don't haggle."]
BUY_CROPS_GODRIC = ["{n} {crops}? {P} each, {c} coins, friend. Deal?", "I'll take {n} {crops} at {p} apiece. {c} coins.",
                    "Bring them here. {c} coins for {n} {crops}."]
FARMER_NO_BUY = ["Buy crops? I grow my own. Sell them to Godric.", "Why would I buy crops? Take them to the market.", "I've got crops coming out my ears. Godric buys."]
MARKET_CLOSED = ["The market's shut. Come back after eight.", "Stalls are closed, friend. Morning, after eight."]
DRINK_SELL = ["One ale, three coins. Here.", "Ale it is. Three coins.", "{n} ales, {c} coins. Drink slow."]
DRINK_CLOSED = ["We're closed. Opens at ten.", "Nothing poured before ten, traveller."]
AFTER_YES = ["Done. Pleasure.", "There you go.", "Good. Don't come crying later.", "Right, they're yours.", "Deal. Now off with you."]
AFTER_NO = ["Your loss.", "Suit yourself.", "Then stop wasting my time.", "Fine. Cheapskate.", "Hmph. Fine."]
INSULT_BACK = {
    "warm": ["Oi! Watch your mouth.", "Charming. Say that again and you'll be eating dirt.", "Bad day? Don't take it out on me.",
             "Hah. You'll regret that when you need a favour."],
    "cold": ["Say that again, I dare you.", "Go to hell.", "Who asked you, you little rat?", "Get out of my face.",
             "Big words for someone who can't keep a seedling alive.", "Piss off.", "You've got a filthy mouth. Bugger off."],
    "hate": ["Get lost before I lose my temper.", "Same to you, you bastard.", "You're the worst thing to happen to this valley.",
             "Go to hell and stay there.", "I've nothing to say to you. Piss off."],
}
SMALL_HATE = ["What do you want?", "Oh. It's you. Go away.", "Don't talk to me.", "Ugh. Keep walking.", "I'm busy. Bugger off.",
              "You again. Wonderful."]
SMALL_COLD = ["Hm. Morning.", "What is it?", "Busy. Make it quick.", "Fine, I suppose. What do you want?", "It's a day. Same as any."]
SMALL_WARM = ["Not bad. Busy. What about you?", "Better now the sun's out. What do you need?", "Ha, you again. Good to see you.",
              "Can't complain. Well, I can, but I won't."]

# ---------------------------------------------------------------- building rows
rows, counts = [], Counter()

def add(kind, name, messages):
    rows.append({"id": f"V2-{kind}-{len(rows):05d}", "kind": "reply2" if kind != "approach" else "approach",
                 "case": kind, "messages": [{"role": "system", "content": PERSONAS[name]["system"]}] + messages})
    counts[kind] += 1

def u(c): return {"role": "user", "content": c}
def a(c): return {"role": "assistant", "content": c}

def place_line(bank, place):
    return pick(bank, p=random.choice(PLACE_WORDS[place]))

def go_case(name, bank, kind):
    place = random.choice(places_for(name))
    st = State(name, tone=random.choice(["warm", "warm", "cold", "cold", "hate"]))
    line = place_line(bank, place)
    if st.tone == "hate":
        out = answer(voiced(name, "hate", pick(REFUSE_HATE)), "refuse")
    elif place == "tavern" and not st.tavern_open and st.h < 10 and name != "Bram":
        out = answer(voiced(name, st.tone, pick(GO_CLOSED_TAVERN)), "go_to", "tavern")
    elif st.tone == "cold" and st.liking < -.1 and random.random() < .4:
        out = answer(voiced(name, "cold", pick(REFUSE_COLD)), "refuse")
    else:
        out = answer(voiced(name, st.tone, pick(GO_YES[st.tone], P=PLACE_SAY[place])), "go_to", place)
    add(kind, name, [u(first_user(st, line)), a(out)])

def follow_case(name):
    st = State(name, tone=random.choice(["warm", "warm", "cold", "hate"]))
    line = random.choice(FOLLOW)
    if st.tone == "hate": out = answer(voiced(name, "hate", pick(REFUSE_HATE)), "refuse")
    elif name in ("Godric", "Bram") and "serving" in st.doing: out = answer("Can't, I'm minding the " + ("stall" if name == "Godric" else "tavern") + ". Another time.", "refuse")
    elif st.tone == "cold" and random.random() < .45: out = answer(voiced(name, "cold", pick(REFUSE_COLD)), "refuse")
    else: out = answer(voiced(name, st.tone, pick(FOLLOW_YES[st.tone])), "follow_player")
    add("follow", name, [u(first_user(st, line)), a(out)])

def stop_case(name):
    st = State(name, tone=random.choice(["warm", "cold", "hate"]), doing="walking with the traveller")
    told = [("Come with me for a bit.", random.choice(["Fine, lead the way.", "Alright, I'm coming."]), "follow_player")]
    out = answer(voiced(name, st.tone, pick(STOP_OK[st.tone])), "stop")
    add("stop", name, [u(first_user(st, random.choice(STOP), told)), a(out)])

def stop_two_turn(name):
    """Agrees to follow, then is told to stop in the next line of the same talk."""
    st = State(name, tone=random.choice(["warm", "cold"]))
    first = answer(voiced(name, st.tone, pick(FOLLOW_YES[st.tone])), "follow_player")
    add("stop", name, [u(first_user(st, random.choice(FOLLOW))), a(first),
                       u("Traveller: " + random.choice(STOP)), a(answer(pick(STOP_OK[st.tone]), "stop"))])

def stop_errand_case(name):
    place = random.choice(places_for(name))
    st = State(name, tone=random.choice(["warm", "cold"]), doing=f"on your way to: go to the {place}")
    told = [(place_line(GO_TO, place), "Fine, I'm going.", f"go_to {place}")]
    add("stop", name, [u(first_user(st, random.choice(STOP_ERRAND), told)), a(answer(pick(STOP_ERRAND_OK), "stop"))])

def money_case(name):
    n = random.choice([1, 2, 3, 5, 10])
    st = State(name, tone=random.choice(["warm", "warm", "cold", "cold", "hate"]))
    line = pick(MONEY, n=n)
    give_n = min(n, 3, st.money)
    generous = name in ("Mara", "Edda", "Hal", "Bram")
    if st.tone == "hate": out = answer(voiced(name, "hate", pick(REFUSE_HATE)), "refuse")
    elif st.money == 0: out = answer(voiced(name, st.tone, pick(MONEY_NONE)), "refuse")
    elif st.tone == "warm" and generous and give_n > 0 and random.random() < .45:
        out = answer(voiced(name, "warm", pick(MONEY_GIVE, n=give_n)), "give", "coins", give_n)
    else: out = answer(voiced(name, st.tone, pick(MONEY_NO[st.tone])), "refuse")
    add("money", name, [u(first_user(st, line)), a(out)])

def seeds_ask_case(name):
    if ROLE[name] != "farmer": return
    n = random.choice([1, 2, 3])
    st = State(name, tone=random.choice(["warm", "cold", "hate"]))
    asked = random.choice(CROPS) if random.random() < .5 else None
    line = pick(SEEDS_ASK_TYPED, n=n, crop=asked) if asked else pick(SEEDS_ASK, n=n)
    if st.tone == "hate": out = answer(pick(REFUSE_HATE), "refuse")
    elif asked and asked != st.grows:
        out = answer(voiced(name, st.tone, pick(NOT_MY_CROP, mine=PLURAL[st.grows], theirs=PLURAL[asked], Theirs=PLURAL[asked].capitalize())), "refuse")
    elif st.seeds < 2: out = answer(voiced(name, st.tone, pick(SEEDS_NONE)), "refuse")
    elif st.tone == "warm" and name in ("Mara", "Edda", "Hal") and random.random() < .6:
        out = answer(voiced(name, "warm", pick(SEEDS_GIVE, n=min(n, st.seeds), crop=st.grows)), "give", seeds_of(st.grows), min(n, st.seeds))
    else: out = answer(voiced(name, st.tone, pick(MONEY_NO[st.tone] if st.tone != "hate" else REFUSE_HATE).replace("coins", "seeds").replace("Coins", "Seeds").replace("Money", "Seeds")), "refuse")
    add("seeds_ask", name, [u(first_user(st, line)), a(out)])

def trade_case(name):
    """The player wants to buy from the villager (followed, half the time, by a yes or a no)."""
    n = random.choice([1, 2, 3, 4, 5])
    st = State(name, tone=random.choice(["warm", "cold", "cold", "hate"]))
    asked = random.choice(CROPS) if random.random() < .55 else None   # a crop named in the player's words
    if name == "Bram":
        line, good = pick(DRINK, n=min(n, 2)), "drink"
        n = 2 if "2" in line else 1
    elif name == "Godric" or random.random() < .75:
        line, good = (pick(BUY_TYPED, n=n, crop=asked) if asked else pick(BUY_FROM, n=n)), "seeds"
    else:
        line, good = (pick(BUY_CROPS_TYPED, n=n, crops=PLURAL[asked]) if asked else pick(BUY_CROPS_FROM, n=n)), "crops"
    # What they would hand over: the farmer's own crop; Godric's seeds of the day.
    crop = asked or (st.grows if name != "Godric" else random.choice(st.on_sale))
    price = 3 if good == "drink" else SEED_PRICE[crop] if good == "seeds" else SELL_PRICE[crop]
    target = "drink" if good == "drink" else seeds_of(crop) if good == "seeds" else PLURAL[crop]
    offered = False
    if st.tone == "hate": out = answer(voiced(name, "hate", pick(REFUSE_HATE)), "refuse")
    elif good == "drink":
        if not st.tavern_open: out = answer(pick(DRINK_CLOSED), "refuse")
        else: out, offered = answer(voiced(name, st.tone, pick(DRINK_SELL, n=n, c=n * price)), "sell", "drink", n), True
    elif name == "Godric" and not st.market_open: out = answer(pick(MARKET_CLOSED), "refuse")
    elif name == "Godric" and good == "seeds" and crop not in st.on_sale:
        a_, b_ = st.on_sale
        out = answer(voiced(name, st.tone, pick(GODRIC_NOT_TODAY, crop=crop, Crop=crop.capitalize(), a=a_, b=b_)), "refuse")
    elif name != "Godric" and crop != st.grows:
        out = answer(voiced(name, st.tone, pick(NOT_MY_CROP, mine=PLURAL[st.grows], theirs=PLURAL[crop], Theirs=PLURAL[crop].capitalize())), "refuse")
    elif name == "Godric" or (good == "seeds" and st.seeds > n + 2) or (good == "crops" and st.crops >= n):
        bank = SELL_SEEDS if good == "seeds" else SELL_CROPS
        out, offered = answer(voiced(name, st.tone, pick(bank, n=n, c=n * price, p=price, P=str(price), crop=crop, crops=PLURAL[crop])), "sell", target, n), True
    else: out = answer(voiced(name, st.tone, pick(SEEDS_NONE if good == "seeds" else ["I need my crops. Go to Godric.", "Not selling. Market's that way."])), "refuse")
    msgs = [u(first_user(st, line)), a(out)]
    if offered and random.random() < .5:
        if random.random() < .6: msgs += [u("Traveller: " + random.choice(YES)), a(answer(pick(AFTER_YES)))]
        else: msgs += [u("Traveller: " + random.choice(NO)), a(answer(pick(AFTER_NO)))]
    add("trade", name, msgs)

def sell_to_case(name):
    n = random.choice([2, 3, 4, 6])
    st = State(name, tone=random.choice(["warm", "cold", "hate"]))
    crop = random.choice(CROPS)
    named = random.random() < .6
    line = pick(SELL_TO_TYPED, n=n, crops=PLURAL[crop]) if named else pick(SELL_TO, n=n)
    if st.tone == "hate": out = answer(pick(REFUSE_HATE), "refuse")
    elif name == "Godric":
        price = SELL_PRICE[crop]
        out = (answer(pick(BUY_CROPS_GODRIC, n=n, c=n * price, p=price, P=str(price), crops=PLURAL[crop] if named else "crops"),
                      "buy", PLURAL[crop] if named else "crops", n) if st.market_open else answer(pick(MARKET_CLOSED), "refuse"))
    else: out = answer(voiced(name, st.tone, pick(FARMER_NO_BUY)), "refuse")
    add("sell_to", name, [u(first_user(st, line)), a(out)])

def insult_case(name):
    st = State(name, tone=random.choice(["warm", "cold", "cold", "hate"]))
    add("insult", name, [u(first_user(st, random.choice(INSULTS))), a(answer(voiced(name, st.tone, pick(INSULT_BACK[st.tone]))))])

def small_case(name):
    st = State(name, tone=random.choice(["hate", "hate", "cold", "warm"]))
    bank = {"hate": SMALL_HATE, "cold": SMALL_COLD, "warm": SMALL_WARM}[st.tone]
    add("small", name, [u(first_user(st, random.choice(SMALL))), a(answer(voiced(name, st.tone, pick(bank))))])

def hate_any_case(name):
    """Someone who can't stand the player gets any request: always refuse."""
    st = State(name, tone="hate")
    place = random.choice(places_for(name))
    line = random.choice([place_line(GO_TO, place), random.choice(FOLLOW), pick(MONEY, n=3), pick(BUY_FROM, n=2), pick(SEEDS_ASK, n=2)])
    add("hate", name, [u(first_user(st, line)), a(answer(voiced(name, "hate", pick(REFUSE_HATE)), "refuse"))])

# Villagers walking up to the player with a request (src/scene quests; ApproachPrompt).
REQUESTS = [("{n} {crops} from your harvest", "crops"), ("{n} {crop} seeds", "seeds"), ("help watering my plot", "help"),
            ("someone to keep the crows off my field", "help")]
APPROACH = {
    "warm": ["You there! I need {req}, and I'll give you {rew}. Deal?", "Got a moment? I need {req}. There's {rew} in it for you.",
             "I could use a hand. I need {req}, and {rew} is yours.", "Listen, I need {req}. I'll pay {rew}. What do you say?",
             "Do me a favour? I'm after {req}. {Rew} for your trouble."],
    "cold": ["You. I need {req}. {Rew}, no more. Interested?", "I wouldn't ask, but I need {req}. {Rew} for it. Take it or leave it.",
             "Hey. I need {req}. I'll pay {rew}. Don't make me regret asking.", "Look, I need {req}. You'll get {rew}. Well?"],
    "hate": ["I hate asking you of all people. I need {req}. I'll pay {rew}. Don't get ideas.",
             "Don't look so smug. I need {req}, and I'll pay {rew}. That's all.",
             "Damn it, there's nobody else. I need {req}, for {rew}. Yes or no?"],
}

QUEST_YES = {"warm": ["Good. Bring them when you can.", "Thank you. Don't forget, mind.", "That's a weight off. See you soon.",
                      "Knew I could count on you."],
             "cold": ["Good. Don't make me chase you.", "Fine. You'd better turn up.", "Right. Don't forget, or I won't ask twice."],
             "hate": ["Hmph. We'll see if you keep your word.", "Don't let me down, or else.", "Fine. Don't expect a thank you."]}
QUEST_NO = {"warm": ["Ah well. Another time, then.", "Fair enough. I'll ask someone else."],
            "cold": ["Figures. Forget I asked.", "Typical. Off with you then.", "Damn. Fine."],
            "hate": ["Of course not. Useless.", "Should've known. Piss off then."]}

def approach_case(name):
    st = State(name, tone=random.choice(["warm", "warm", "cold", "hate"]))
    n = random.choice([2, 3, 4, 5])
    req_t, kind = random.choice(REQUESTS if ROLE[name] == "farmer" else REQUESTS[:2])
    wanted = random.choice([c for c in CROPS if c != st.grows])
    req = req_t.format(n=n, crops=PLURAL[wanted], crop=wanted)
    rewards = [f"{random.choice([4, 6, 8, 10, 12])} coins"] * 2 + ([f"{random.choice([2, 3, 5])} {st.grows} seeds"] if kind != "seeds" and st.grows and ROLE[name] != "tavern_keeper" else [])
    if name == "Bram": rewards.append("a free drink")
    rew = random.choice(rewards)
    say = pick(APPROACH[st.tone], req=req, rew=rew, Req=req[0].upper() + req[1:], Rew=rew[0].upper() + rew[1:])
    msgs = [u(approach_user(st, req, rew)), a(answer(voiced(name, st.tone, say)))]
    if random.random() < .6:  # the player's answer: the game takes the job on a yes, the villager just reacts
        if random.random() < .65: msgs += [u("Traveller: " + random.choice(YES + ["Sure, I'll bring them.", "ok i'll do it"])), a(answer(pick(QUEST_YES[st.tone])))]
        else: msgs += [u("Traveller: " + random.choice(NO + ["Not now.", "I'm busy, sorry."])), a(answer(pick(QUEST_NO[st.tone])))]
    add("approach", name, msgs)

# The player's deeds in the villager's memory (src/ai/Dialogue.cpp PlayerMemoryLines, scene/VillageEvents.cpp):
# asked about them, the villager says it was the player ("you"), never itself.
WITH_PLAYER = "Your earlier talks and dealings with this traveller (the person in front of you; speak to them as 'you'):\n"
DEED_NOTE = "\n(What the traveller did, they did, not you: speak of it to them as 'you'.)"
DEEDS = [
    ("the traveller chased the crows and foxes off your field", ["who scared the crows out of your fields", "who chased the crows off your field?",
     "do you know who chased off those crows?", "remember the crows on your field?", "who kept the foxes away from your crops?"],
     ["You did, and I'm grateful.", "That was you! Saved my {crop}.", "You, of course. Those crows would've had the lot.",
      "Why, you did. I saw you waving them off."], ["You did. I noticed.", "That was you. I'll give you that."], ["You did. Doesn't make us friends."]),
    ("the traveller chased a thief off your field in the night and saved {n} crops", ["who chased that thief off my field?",
     "do you remember who saved your crops last night?", "who stopped the thief?", "did anyone help you with that thief?"],
     ["You did! Saved {n} of my {crop}, you did.", "That was you, and I won't forget it.", "You chased him off. I owe you."],
     ["You did. I owe you for that.", "That was you. Fair's fair."], ["You did. I'm still not sure why."]),
    ("the traveller brought you the {goods} you asked for, and you paid them {c} coins", ["did I ever bring you anything?",
     "remember what I brought you?", "who brought you those {plural}?", "were the {plural} I brought any good?"],
     ["You brought me the {goods}, and I paid you {c} coins. Good ones, too.", "You did, the {goods}. Thank you again.",
      "Those were yours, the {goods}. Lovely."], ["You brought the {goods}. I paid you. We're square.", "The {goods}, from you. Fine ones."],
     ["You brought the {goods}. I paid. That's all."]),
]

def deed_line(st, text):
    when = f"Day {max(1, st.day - random.randint(0, 2))} {random.choice(['morning', 'afternoon', 'evening'])}"
    if random.random() < .35: when = f"Day {st.day} {random.choice(['afternoon', 'evening'])} and " + when
    return f"- {when}: {text} (the traveller did this, not you)\n"

def deed_case(name):
    st = State(name, tone=random.choice(["warm", "warm", "warm", "cold", "hate"]))
    deed, asks, warm, cold, hate = random.choice(DEEDS if ROLE[name] == "farmer" else DEEDS[2:])
    crop = st.grows or random.choice(CROPS)
    wanted = random.choice([x for x in CROPS if x != crop])
    n, c = random.randint(2, 5), random.choice([8, 10, 12, 15, 20])
    slots = dict(crop=PLURAL[crop], n=n, goods=f"{n} {PLURAL[wanted]}", plural=PLURAL[wanted], c=c)
    line = deed_line(st, deed.format(**slots))
    ask = random.choice(asks).format(**slots)
    say = voiced(name, st.tone, random.choice({"warm": warm, "cold": cold, "hate": hate}[st.tone]).format(**slots))
    if random.random() < .5:  # the first line of a talk: the facts block lists the deed
        msgs = [u("[" + st.facts() + "\n" + feeling(st.liking) + "\n" + WITH_PLAYER + line + "]\nTraveller: " + ask + DEED_NOTE), a(answer(say))]
    else:                     # later in a talk: recalled by the player's words
        hello = random.choice(SMALL)
        msgs = [u(first_user(st, hello)), a(answer(voiced(name, st.tone, pick({"hate": SMALL_HATE, "cold": SMALL_COLD, "warm": SMALL_WARM}[st.tone])))),
                u("[" + WITH_PLAYER + line + "]\nTraveller: " + ask + DEED_NOTE), a(answer(say))]
    add("deed", name, msgs)

# A taken request (src/scene/Quests.cpp): the player's inventory decides. Carrying the goods hands them over as the
# talk opens and the villager thanks them; without them, the villager hears how things stand and never says it got them.
THANKS = {"warm": ["Oh, the {goods}! Thank you, they're perfect.", "You brought them! Thank you, that's a weight off.",
                   "Lovely {plural}. Worth every coin, thank you."],
          "cold": ["The {goods}. Good. Thanks.", "Hm, you actually brought them. Thanks."],
          "hate": ["Hmph. You brought them. Fine, thanks.", "The {goods}. About time. Thanks, I suppose."]}
NOT_DONE = {"warm": ["You've no {plural} on you yet. Bring them when you have them.", "That's not {goods}, is it? Bring them when you can.",
                     "No {plural} yet, I see. I'll wait."],
            "cold": ["You're not carrying any {plural}. Come back when you are.", "Where are they? You've got none on you."],
            "hate": ["You've got nothing. Don't waste my time.", "No {plural}. Typical."]}
LATER_OK = {"warm": ["Alright, I'll be waiting. Don't forget.", "Take your time, just don't forget me."],
            "cold": ["Fine. Don't take too long.", "Later, then. Don't make me chase you."],
            "hate": ["Later. Sure. We'll see.", "Of course you haven't. Hurry up."]}

def quest_facts(goods, c, hours, carry):
    return (f"Your request to the traveller: you asked them to bring you {goods} for {c} coins, and they agreed. They have {hours} hours left. "
            f"They {carry}, so the request is not done yet and they can't hand the {goods} over. Don't say you got them.")

def quest_thanks_case(name):
    st = State(name, tone=random.choice(["warm", "warm", "cold", "hate"]))
    wanted = random.choice([x for x in CROPS if x != st.grows])
    n, c = random.randint(2, 4), random.choice([8, 10, 12, 15, 20])
    goods = f"{n} {PLURAL[wanted]}"
    done = (f"The traveller has just come to you and handed you the {goods} you asked for, and you paid them {c} coins. Your request "
            "is done. Thank them; don't give or pay anything more. Say it in one or two sentences, in your own way.")
    add("quest_thanks", name, [u("[" + st.facts() + "\n" + feeling(st.liking) + "\n" + done + "]"),
                               a(answer(voiced(name, st.tone, pick(THANKS[st.tone], goods=goods, plural=PLURAL[wanted]))))])

def quest_open_case(name):
    st = State(name, tone=random.choice(["warm", "warm", "cold", "hate"]))
    wanted = random.choice([x for x in CROPS if x != st.grows])
    n, c, hours = random.randint(2, 4), random.choice([8, 10, 12, 15, 20]), random.randint(1, 9)
    goods, have = f"{n} {PLURAL[wanted]}", random.choice([0, 0, 1])
    carry = "carry none" if have == 0 else f"carry only {have} {wanted if have == 1 else PLURAL[wanted]}"
    if random.random() < .55:
        said = random.choice([f"here are your {PLURAL[wanted]}", "here you go", "I brought them", f"got your {PLURAL[wanted]}!", "yes, here"])
        told = (f"The traveller talks as if they brought your {goods}, but they {carry}. Nothing changes hands and you pay nothing; "
                "tell them so. Your request still stands.")
        bank = NOT_DONE[st.tone]
    else:
        said = random.choice(["not yet, sorry", "I'll bring them later", f"my {PLURAL[wanted]} aren't ready yet", "working on it", "soon, I promise"])
        told = (f"The traveller hasn't brought your {goods} yet (they {carry}) and says they will bring them later. They have {hours} hours "
                "left. Your request still stands; nothing changes hands.")
        bank = LATER_OK[st.tone]
    first = ("[" + st.facts() + "\n" + feeling(st.liking) + "\n" + quest_facts(goods, c, hours, carry) + "\n" + talks_block(st, []) + "]\n"
             + "[" + told + "]\nTraveller: " + said)
    add("quest_open", name, [u(first), a(answer(voiced(name, st.tone, pick(bank, goods=goods, plural=PLURAL[wanted]))))])

PER_VILLAGER = [(lambda n: go_case(n, GO_FIRST, "go_first"), 22), (lambda n: go_case(n, GO_TO, "go_to"), 22), (follow_case, 18),
                (stop_case, 16), (stop_two_turn, 10), (stop_errand_case, 6), (money_case, 22), (seeds_ask_case, 14),
                (trade_case, 36), (sell_to_case, 16), (insult_case, 16), (small_case, 14), (hate_any_case, 16), (approach_case, 18),
                (deed_case, 16), (quest_thanks_case, 8), (quest_open_case, 12)]
scale = .25 if EVAL else 1
for name in NAMES:
    for fn, n in PER_VILLAGER:
        for _ in range(max(2, int(n * scale))): fn(name)

# ---------------------------------------------------------------- the first set, refreshed
OLD_STOCK = re.compile(r", (\d+) crops and (\d+) seeds\.")
OLD_MARKET = re.compile(r"Market: crops sell for \d+ coins, seeds cost \d+, open")

def new_facts(text, name, grows, on_sale):
    """Base rows were written before crop types: give them the facts the game writes now."""
    if PERSONAS[name]["role"] == "farmer":
        text = OLD_STOCK.sub(lambda m: f"; you grow {PLURAL[grows]} and have {m[1]} {PLURAL[grows]} and {m[2]} {grows} seeds.", text)
    else:
        text = OLD_STOCK.sub(".", text)
    paid = ", ".join(f"{PLURAL[c]} {SELL_PRICE[c]}" for c in CROPS)
    sold = " and ".join(f"{c} seeds ({SEED_PRICE[c]} each)" for c in on_sale)
    return OLD_MARKET.sub(f"Market: the merchant pays {paid} coins each and sells {sold} today; open", text)

def refresh(row):
    sys_old = row["messages"][0]["content"]
    name = sys_old[len("You are "):].split(",")[0]
    if name not in PERSONAS: return None
    row["messages"][0]["content"] = PERSONAS[name]["system"]
    grows, on_sale = random.choice(CROPS), random.sample(CROPS, 2)
    for m in row["messages"][1:]:
        if m["role"] == "user": m["content"] = new_facts(m["content"], name, grows, on_sale)
    if row["kind"] == "reply":
        first = row["messages"][1]["content"]
        cut = first.find("\n", first.find("Tavern: "))
        if cut > 0:
            acted = json.loads(row["messages"][2]["content"]).get("action")
            r = random.choice([-.2, 0, .1]) if acted == "refuse" else random.choice([0, .1, .3, .5, .7])
            row["messages"][1]["content"] = first[:cut] + "\n" + feeling(r) + first[cut:]
    return row

if not EVAL:
    base = [refresh(json.loads(l)) for l in open(os.path.join(HERE, "base_dataset.jsonl"), encoding="utf-8")]
    rows = [r for r in base if r] + rows

ONE = re.compile(r"(?<![\d.])1 (wheat|corn|carrot|pumpkin)s?( seeds)?\b")
def one(m): return f"1 {m[1]}" + (" seed" if m[2] else "")
for r in rows:   # what people say; the facts block stays exactly as the game writes it
    for m in r["messages"][1:]:
        head, cut, said = m["content"].rpartition("]\n")
        m["content"] = head + cut + ONE.sub(one, said)

out_name = "eval_set.jsonl" if EVAL else "villagers_dataset.jsonl"
random.shuffle(rows)
with open(os.path.join(HERE, out_name), "w", encoding="utf-8", newline="\n") as f:
    for r in rows: f.write(json.dumps(r, ensure_ascii=False) + "\n")
if not EVAL:
    with open(os.path.join(HERE, "villagers_dataset_review.txt"), "w", encoding="utf-8", newline="\n") as f:
        for r in rows:
            if not r.get("case"): continue
            f.write(f"=== {r['id']} {r['case']}\n")
            for m in r["messages"][1:]:
                f.write(("> " if m["role"] == "user" else "< ") + m["content"].split("]\n")[-1].replace("\n", " | ")[-400:] + "\n")
actions = Counter(json.loads(m["content"])["action"] for r in rows for m in r["messages"] if m["role"] == "assistant" and m["content"].startswith("{\"action\""))
print(f"wrote {len(rows)} rows to {out_name}")
print("new cases:", dict(counts))
print("actions:", dict(actions))
