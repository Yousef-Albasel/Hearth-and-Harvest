#pragma once
#include "NPC/JobPlanner.h"
#include "NPC/Activities.h"
#include "NPC/UtilityPlanner.h"
#include "environment/ActivitySpot.h"
#include "scene/VillageEvents.h"
#include "environment/Farm.h"
#include "environment/Colliders.h"
#include "environment/Sky.h"
#include "engine/GameClock.h"
#include "environment/PropModels.h"
#include "scene/Village.h"
#include "scene/Doors.h"
#include "NPC/NPC.h"
#include "player/FirstPersonController.h"
#include <deque>
#include "persistence/WorldQuery.h"
#include "ai/Dialogue.h"
#include <filesystem>
#include <algorithm>
#include <memory>
#include <vector>

enum class SceneObject { None, World, Sky, Terrain, Farm, NPC, Player, Map, Props };

// Game state and commands. No ImGui or editor dependency.
class Scene {
public:
    void Init();
    void Update(float dt, bool updatePlayer);
    void UpdatePreview(float dt) { for (auto& npc : npcs) npc->AdvancePreview(dt); }
    void StopNPCs();
    void LoadNPCModel(ModelType type);
    void PreviewAnimation(const std::string& clip);
    void ReloadAnimations();
    void Interact();
    // Conversation (tier 1): E next to a villager (T also for the merchant) opens the chat box.
    void Talk();                                  // T: talk to the nearest villager in front
    NPC* TalkTarget(bool includeMerchant);        // nearest visible villager within talkReach, roughly in front
    std::string TalkHint();                       // "[E] Talk to Bram" or ""
    static constexpr float talkReach = 2.6f;
    ai::Dialogue dialogue;
    void Log(const std::string& message);
    world::WorldSnapshot CaptureWorld() const;
    world::WorldQuery ObserveWorld() const;
    world::Result SaveWorld(const std::filesystem::path& path);
    world::Result LoadWorld(const std::filesystem::path& path);
    // The editor's world file (Scene > Save World writes it). Loaded at start when it exists, on top of
    // the village built from assets/world/village.json; the player's saved game then loads over it.
    static inline std::filesystem::path worldPath = "../saves/world.json";
    // The player's saved game (src/scene/GameSave.cpp): the clock, the player and purse, every villager's
    // place, coins, goods, needs and liking, the farm's soil and crops, and a request in progress.
    // The village layout comes from village.json (and saves/world.json when present) each start, so it isn't in the file.
    // Saved only when the player picks Save in the Esc menu; loaded at start when the file exists.
    static inline std::filesystem::path savePath = "../saves/game-save.json";
    bool SaveGame(std::string& message);
    bool LoadGame(std::string& message);
    bool PaintFarmTile(int x, int z, bool add);
    bool SetTileBlocked(int x, int z, bool blocked);
    std::string AddLabel(const std::string& name, glm::vec3 center);
    bool UpdateLabel(const std::string& id, const std::string& name, glm::vec3 center);
    bool RemoveLabel(const std::string& id);
    const world::MapLabel* FindLabel(const std::string& id) const;
    // Props: static models (houses, fences...). y is snapped to the ground.
    std::string AddProp(const std::string& model, glm::vec3 position, float yaw, float scale, float lift = 0); // lift: above the ground
    bool UpdateProp(const std::string& id, glm::vec3 position, float yaw, float scale);
    bool RemoveProp(const std::string& id);
    const world::Prop* FindProp(const std::string& id) const;
    glm::vec2 PropFootprint(const std::string& model, float scale); // from the catalog's "blocks" rule
    // Solid shapes walkers slide along (props + Blocked tiles), rebuilt after edits.
    const ColliderWorld& Colliders();
    bool collidersDirty = true;   // set by anything that adds, moves or removes a solid
    Doors doors;                  // walk-in houses: per-wall collision and hinged doors (E opens and closes)
    const GrassManager* clearedGrass = nullptr; // the grass that last got the house-floor clearings
    unsigned bedsAssigned = ~0u;  // doors.layoutRevision when villagers last got their beds
    void AssignBeds();            // each farmer gets the free bed nearest its home (Doors::Beds)
    // The player's own fields ("plots" in village.json).
    std::vector<PlotBounds> playerPlots;
    // Farming acts on the tile the player looks at: the view ray's hit on the ground within farmReach of
    // the feet, else the tile just ahead. False when that tile isn't farmland.
    bool FarmTarget(int& x, int& z) const;
    static constexpr float farmReach = 3.5f;
    std::string FarmOwner(int x, int z) const;   // "Your field", "Mara's farm" or "Field"
    std::string FarmHint() const;                // the targeted tile's action ("[E] Water") or ""
    // Sleeping in the player's own bed: E at the bed lies down and the clock runs fast; Space wakes.
    bool sleeping = false;
    const Doors::Bed* PlayerBed() const;         // the player's bed within reach, or nullptr
    void Sleep();
    void WakeUp();
    static constexpr float sleepMinutesPerDay = 1; // 2.5 real seconds per game hour (the clock's lowest valid speed)
    float awakeMinutesPerDay = 20;
    glm::vec3 sleepReturn{0};
    glm::vec2 sleepLook{0};
    double sleptAt = 0;                          // game hours when the player lay down
    unsigned propsRevision = 0;   // bumped whenever props change (renderers cache their draw batches)
    static constexpr float playerRadius = .35f, npcRadius = .3f;
    std::vector<world::MapLabel> labels;
    std::vector<world::Prop> props;
    PropModels propModels;                  // GPU model cache, one per asset path
    std::vector<PropCatalogEntry> propCatalog; // placeable models from assets/world/village.json
    std::string worldId = "default-world", playerId = "player_01";
    Farm farm;
    Sky sky;
    // Every villager. Each persona file in assets/personas spawns one NPC on a new game.
    std::vector<std::unique_ptr<NPC>> npcs;
    std::vector<VillagePlaces> routines; // per NPC: home, well, barn, market and plaza spots for the daily routine
    Economy economy;                     // prices and opening hours (assets/world/market.json)
    // Living villagers (docs/living-villagers.md): what they can do at activity spots, the spots,
    // and trouble around the village (raiders, a thief, how villagers feel about the player).
    ActivityLibrary activities;          // assets/world/activities.json
    std::vector<world::ActivitySpot> spots;
    void RebuildPropSpots();             // drop and rebuild the spots that catalog rules put next to props
    std::string AddSpot(const std::string& kind, glm::vec3 position, float yaw);
    bool UpdateSpot(const std::string& id, const std::string& kind, glm::vec3 position, float yaw);
    bool RemoveSpot(const std::string& id);
    VillageEvents events;
    // Each villager's last scored options ("fish 1.42, farm 1.10, chat .80"), for the inspector.
    std::vector<ScoredOption> PlanOptions(size_t index);
    // What a farmer's planner sees now; seat: the tavern seat offered (-1 none).
    PlanContext PlanContextFor(size_t index, int& seat);
    // Sets each job's clip and hand prop for this villager's model.
    void DressJobs(const NPC& npc, std::vector<Job>& jobs) const;
    // The first clip of activities.json's list for `key` that this villager's model has ("" if none).
    std::string ClipFor(const NPC& npc, const std::string& key, bool randomPick = false) const;
    // A held prop's world transform (false when the villager holds nothing or its model is missing).
    bool HandPropTransform(const NPC& npc, std::string& model, glm::mat4& transform);
    // Tavern garden seats; seatOwners[i] is the id of the NPC holding seat i tonight ("" when free).
    std::vector<VillageLayout::Seat> tavernSeats;
    std::vector<std::string> seatOwners;
    glm::vec3 tavern{0}, tavernDoor{0};
    // Actions villagers agreed to in conversation (VillageLife.cpp): go_to walks there and stays a
    // while, follow_player walks with the player, give/sell/buy move coins and goods.
    void CarryOutActions();
    bool SendTo(NPC& npc, const std::string& target);
    // What happened: shown says it for the player ("Godric gives you 4 pumpkin seeds", "Godric has no carrot seeds
    // to give"), forVillager for the villager's next prompt ("You hand the traveller 4 pumpkin seeds").
    struct ExchangeResult { bool ok = false; std::string shown, forVillager; };
    ExchangeResult Exchange(NPC& npc, const std::string& kind, const std::string& good, int amount, NPC* other);
    std::string followerId; double followUntil = 0; // the villager walking with the player, until (game hours)
    void StopFollowing(const std::string& why);
    // A deal a villager offered the player (sell to or buy from them); a "yes" in the next line takes it.
    // Villagers' requests (Quests.cpp): one at a time, a villager walks up and asks for a few crops or seeds.
    struct Quest {
        enum State { None, Walking, Asked, Accepted } state = None;
        std::string npcId, good;    // good: "crops" or "seeds"
        int kind = CropCorn;        // which crop (environment/Goods.h)
        int amount = 0, reward = 0; // reward: coins
        double until = 0;           // game hours: give up walking / the job lapses
        bool handedOver = false;
        bool doubted = false;       // the player once said they won't bring it; a second time calls it off
    } quest;
    double nextQuestAt = 2;         // game hours
    void UpdateQuests();
    void StartQuest(NPC& npc);     // this villager sets off to ask the player
    void QuestAnswer(NPC& npc, const std::string& said);
    // The request as the villager in a talk sees it, for their prompt ("" when they asked for nothing):
    // what they asked for, the reward, the deadline and whether the player carries the goods now.
    std::string QuestFacts(const NPC& npc);
    bool QuestWaiting(const NPC& npc) const; // this villager waits on a request the player took
    std::string QuestGoods() const;          // "4 pumpkins"
    int QuestCarried() const;                // how many of the requested goods the player carries
    // The player talks to the giver of a taken request while carrying the goods: they change hands now, whatever
    // the words. Returns what the villager is told ("" when nothing was handed over).
    std::string QuestHandIn(NPC& npc);
    // What the player's words meant for the request (sorted by the model) when they don't carry the goods.
    // Returns what the villager is told before answering ("" for words that aren't about it). A "never"
    // said twice calls the request off.
    std::string QuestIntentHeard(NPC& npc, ai::QuestIntent intent);
    void EndQuest(const std::string& why);
    std::string QuestText();        // "Bring Mara 3 crops (19 coins)" while a request is taken, else ""
    struct Offer { std::string npcId, kind, good; int amount = 0; double until = 0; } offer; // until: game hours
    // The player's line to the villager with a deal on the table: a yes or "give me it" takes it, a no turns it
    // down, anything else leaves it there. The result goes to the chat (Dialogue::Outcome). True when settled.
    bool AnswerOffer(NPC& npc, const std::string& said);
    std::vector<glm::vec3> marketSpots, marketLooks; // where customers stand at each stall, and what they face
    std::vector<glm::ivec2> marketTiles;           // the same spots as walkable tiles
    std::vector<glm::vec3> merchantSpots;          // the merchant's post at each stall
    // The player's own coins, and seeds and harvested crops per crop type (environment/Goods.h).
    // Planting uses a seed of the selected type (Q picks the next one); crops are sold to the merchant.
    struct Purse {
        int money = 10;
        CropStock seeds{{3, 5, 0, 0}}, crops;  // wheat, corn, carrot, pumpkin
        int selected = CropCorn;
    } purse;
    void NextSeed(int direction = 1);            // Q / mouse wheel: the next seed type the player has
    std::string SeedLine() const;                // "Carrot seeds: 5"
    std::string CropLine() const;                // "3 wheat, 2 pumpkins" ("" with none)
    // The two seed types the merchant sells today (they change every day).
    std::vector<int> SeedsOnSale() const;
    int CropPrice(int type) const;               // what the merchant pays today (raiders' scarcity included)
    int SeedPrice(int type) const;
    static constexpr float tradeReach = 3.0f;    // metres from the merchant (or a stall, for "closed")
    const NPC* Merchant() const;                 // nullptr when no persona has role "merchant"
    bool MerchantAtStall() const;                // market hours and he is standing at one of his posts
    bool PlayerNearMerchant() const;
    bool PlayerAtMarket() const;                 // near a stall or the merchant
    std::string TradeHint() const;               // "[E] Trade with Godric", "Market closed (opens 08:00)", or ""
    // E next to the merchant opens the trade panel; keys 1-4 pick a deal while it is open.
    bool tradeOpen = false;
    int tradeChoice = 0;                         // the highlighted deal (W/S or arrows move it, Enter or Space takes it)
    struct Deal { std::string label; int coins; bool possible; int kind = -1, sell = 0, buy = 0; }; // sell -1: all crops
    std::vector<Deal> TradeDeals() const;        // sell all, sell 1, buy 1 seed, buy 5 seeds
    void Trade(int deal);
    int selectedNPC = 0; // the NPC the editor inspects and previews
    NPC& ActiveNPC() { return *npcs[std::clamp(selectedNPC, 0, int(npcs.size()) - 1)]; }
    const NPC& ActiveNPC() const { return *npcs[std::clamp(selectedNPC, 0, int(npcs.size()) - 1)]; }
    NPC* FindNPC(const std::string& id);
    FirstPersonController player;
    glm::vec3 sunDirection{0.5f, 0.8f, -0.5f};
    glm::vec3 sunColor{1.1f, 0.95f, 0.8f}, ambientColor{0.35f, 0.4f, 0.55f};
    // Full-daylight colors; while the clock runs, the sun and ambient colors are scaled from these by time of day.
    glm::vec3 daySunColor{1.1f, 0.95f, 0.8f}, dayAmbientColor{0.35f, 0.4f, 0.55f};
    SkyColors skyColors; // gradient for the clock's hour; the horizon is also the clear color
    // Rendering options the editor's World inspector edits (not saved with the world).
    struct GraphicsSettings {
        bool shadows = true;
        int shadowResolution = 2048;  // texels per side
        float shadowDistance = 100;   // world units covered around the camera
        float fogDensity = .006f;     // aerial perspective toward the horizon color; 0 = off
        bool lanterns = true;         // lanterns light up at night
        float lanternIntensity = 1;   // scales every lantern
    } graphics;
    // 0 by day .. 1 at night: lanterns fade on 18:00-19:00 and off 05:45-06:30.
    float NightLights() const;
    GameClock clock; // world time of day; drives crop growth
    float time = 0, messageTimer = 0; // time: real seconds (cloud/wind animation)
    std::string interactionMessage;
    std::deque<std::string> messages;
private:
    ColliderWorld colliders;
};
