# Living villagers

Farmers decide what to do from their needs, the time of day and their persona, use activity spots
around the village, and react to what the player does. Nobody fights: conflict is opinions,
prices, grumbling, crows and a night thief.

## Needs and the planner

`src/NPC/Needs.h`, `src/NPC/UtilityPlanner.cpp`

- Needs (0 empty, 1 full): hunger, energy, social, fun. They drain every game hour; sleep refills energy.
  Money is a drive, not a need: the poorer a villager, the more selling crops is worth.
- Chores (firewood, water, animals) come due every few game hours (`every` in activities.json).
- When a farmer runs out of jobs, `ScoreOptions` scores every option: sleep, tavern, eat at home,
  chat at the plaza, visit a friend, farm work (by crop urgency), store, sell, buy seeds, each
  activity kind with a free spot, chasing raiders, rest. The winner's jobs go into the normal job
  queue. The top four scores are kept as the villager's plan note (editor: Villager > Needs and plan).
- Persona weights: `"drives": {"social": 1.5, "money": 0.8}` and `"likes": ["fish", "bench"]` in
  `assets/personas/*.json`. Without them, friendliness raises social and greed raises money.
- LLM hook: `NPC::SetDailyGoal({option, bonus, why, day})` adds `bonus` to that option's score for
  that day. Nothing calls it yet; a morning LLM call per villager can set it.

Keeper and merchant keep their fixed routine and do not use the planner.

## Activities and spots

`assets/world/activities.json`, `src/NPC/Activities.cpp`, `src/scene/VillageLife.cpp`

- `kinds`: what can be done at a spot: label, clips (first one the model has wins), seated,
  hours, needs it fills, chore and how often, hand prop, opening hours.
- `jobs`: clips for the ordinary jobs (Water, Harvest, Till, Talk, Eat...) and for movement
  (`run`, `walk_carry`, `walk_tired`, `sit_down`, `stand_up`).
- `props` / `jobProps`: models held in the right hand (`Hand_R`) with length, offset and rotation.
- Spots come from props: a model in `village.json` lists `"spots": [{"kind": "chop", "at": [x, z], "yawDeg": a}]`
  (model-local, world units; no `yawDeg` = face the prop). Every pond gets three fishing spots.
  Spots added in the editor (World > Village life) save with the world.

Clip mapping with the current animations:

| Activity | Clips tried in order |
| --- | --- |
| Tavern drink, eat at home | Drinking / Eating, then Sitting Idle |
| Bench | Sitting Idle (Stand To Sit in, Sit To Stand out) |
| Chat, sell, buy, serve | Talking, Talking1, Talking2 |
| Argue | Arguing, then Talking2 / Talking |
| Plant, harvest | Gardening / Pick Fruit, then Plant |
| Till, chop | Digging (Chopping when added), then Plant |
| Water, draw water, feed | Watering / DrawWater / Feeding, then Pick Fruit or Plant |
| Fish | Fishing Idle |
| Chase raiders | Unarmed Run Forward, Waving |
| Walk with crops | carrying and walking |

A missing clip falls back to the next one; dropping a new FBX named like the first entry
(for example `Chopping.fbx`) into `assets/fbx/people_unity/animations` is enough to use it.

## Liking and conflict

`src/scene/VillageEvents.cpp`

- Each villager's opinion of the player (-1..1) is the dialogue relationship value, saved in village.db.
- Deeds change it and are remembered: scaring crows off someone's field (+), catching the thief
  (+ for the victim), harvesting someone else's crops in front of witnesses (- for the owner and witnesses).
- Gossip: when two villagers start chatting, the milder opinion moves toward the stronger one.
- Below -0.3 a villager grumbles and argues when the player is close; above 0.45 they wave.
- Godric charges up to 80% more for seed and pays less for crops when he dislikes the player, and
  refuses to trade below -0.6.
- Crows (day) and a fox (evening) raid a field every 5 to 10 game hours and eat a crop now and then
  until the player or the farmer comes near.
- From day 2, on some nights a thief comes in from the edge of the map and takes ripe crops.
  Getting close scares them off and returns the crops; brave farmers who are awake give chase.

## Testing

`village-shot` (tools/village_shot.cpp) runs the scene without a window from a script and writes
screenshots and a needs report:

```
hour 9 | speed 60 | run 1200 | crows [farmerId] | fox | thief | like npcId -0.7
player x z | shot out.png eyeX eyeY eyeZ atX atY atZ | spots
```

Run it from `build/` (assets are found at `../assets`): `bin/Debug/village-shot.exe script.txt`.

Assets: see `assets/CREDITS.md` (all CC0).
