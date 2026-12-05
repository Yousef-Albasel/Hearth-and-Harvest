# Market and tavern

## Prices (`assets/world/market.json`)

| Field | Meaning |
|---|---|
| `seedPrice`, `cropPrice` | Coins per seed bought and per crop sold (one crop type for now) |
| `open` | Market hours, `[from, to]` |
| `sellWhenHolding` | A farmer goes to sell when carried + barn crops reach this |
| `sellAfterHour` | ...or sells any crops at all from this hour on |
| `tavern.drinkPrice`, `tavern.open` | What a tavern visit costs, and the tavern's hours |

The file is read at start. When it is missing or invalid the game logs it and uses the defaults.

## Farmer routine (`PlanDay` in `src/NPC/JobPlanner.cpp`)

During work hours (06:00-19:00), while the market is open:

1. **Sell**: carried + barn crops >= `sellWhenHolding`, or any crops after `sellAfterHour`.
   With crops in the barn the farmer first fetches them (*Fetch crops from the barn*), then walks to its stall (*Sell crops at the market*): money += crops x price.
2. **Buy seeds**: seeds < plot tiles still waiting for a seed (tilled plots plus grass to till), and the farmer can pay for at least one while keeping the price of a drink.
3. Otherwise farm jobs, then store crops at the barn, then rest at home.

Each farmer keeps their own barn count (`storedCrops`, saved with the world).

## Evening (19:00-21:00)

Each farmer picks the plaza, the tavern or home. The persona's `"leisure"` favourite is three times as likely as each other option. The pick is fixed per farmer and day, so it doesn't change during the evening. The tavern needs it to be open, the price of a drink in hand, and a free seat; otherwise the farmer goes to the plaza.

Each table in the garden has four seats. A farmer reserves one when planning the visit (`Scene::seatOwners`), so two villagers never share a seat. The reservation ends when the visit does. The visitor sits on the stool facing the table (a seated pose layered over Idle) until 21:00, then pays the keeper.

## Tavern keeper (`PlanKeeperDay`)

The keeper is a persona with `"role": "tavern_keeper"`. Keepers get no farmstead.

| Hours | Keeper does |
|---|---|
| Until 07:00, and from closing (23:00) | Sleeps inside the tavern |
| 07:00 until opening (10:00) | Waits at the door |
| While open | Alternates a short stop beside a table (a different one every half hour) with standing at the door |

## Layout (`assets/world/village.json`, `"tavern"`)

The inn is placed beside a path like a landmark (`path`, `along`, `lateral`), with its door side facing the path. `tables` are `[along, lateral]` in the same frame. Each table is a `table` model ringed by four `seat` models at `seatRadius` tiles. The `yard` rectangle is paved like the paths (no grass). `decor` adds props: lanterns, a bench, a cart and barrels.

Tables, benches, lanterns and the cart collide. Stools don't, so villagers can stand at them. The stools, bench, lantern and cart come from Kenney's Fantasy Town Kit 2.0 (CC0, `assets/buildings/kenney/License.txt`).

## Merchant

The merchant is a persona with `"role": "merchant"` (`assets/personas/npc_merchant.json`, Godric). He has no farm.

| Hours | Merchant |
|---|---|
| 21:00 until 07:00 | Sleeps at the inn |
| From closing (18:00) until 21:00 | Rests at the inn door |
| 07:00 until opening (08:00) | Walks to his stall and waits |
| While open | Keeps one stall, switching to the other every two hours (`MerchantStall`) |

His post at each stall is `places.merchant` in `village.json` (in front of the stall, facing the customers). Farmers trade at whichever stall he keeps at the time.

## Player

Walk up to the merchant (within 3 m) while he is at a stall in market hours: the HUD shows `[E] Trade with Godric`. E opens a small trade panel; keys 1-4 sell all crops, sell 1, buy 1 seed or buy 5 seeds (greyed out when you can't). E again, walking away or closing time closes it. Near the stalls at other times the HUD says `Market closed (opens 08:00)`, or where he is. E next to the merchant never tills or plants. Your purse (coins, seeds, crops) is shown under the clock and saved with the world. Planting a plot uses one seed, and harvesting gives one crop.
