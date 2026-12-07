#pragma once
#include <glm/glm.hpp>
#include <map>
#include <memory>
#include <string>
#include <vector>

class Scene;
class NPC;

// Low-stakes trouble and how villagers feel about the player (no combat anywhere):
//  - Crows land on a farmer's field by day (a fox at dusk) and eat crops until someone walks up.
//  - Some nights a thief sneaks to the fullest field and steals ripe crops; the player or a brave,
//    awake villager walking up chases them off (the crops go back to the farmer).
//  - Deeds change each villager's liking for the player (Dialogue::Relationship, -1..1): scaring
//    off raiders and thieves helps; taking crops from someone's field in sight of anyone hurts.
//  - Villagers who dislike the player grumble when they walk by; ones who like them wave. Godric
//    raises his prices for a player he dislikes and refuses to trade with one he can't stand.
//  - Gossip: when two villagers chat, the listener's opinion moves toward the speaker's, and deeds
//    are remembered (village.db) so the chatter passes them on as news.
struct Raider {
    std::string kind;          // "crow" or "fox"
    std::string owner;         // npc id whose field it raids
    glm::vec3 position{0}, target{0};
    float yaw = 0, eat = 0;    // eat: game hours spent on the current crop tile
    int tileX = -1, tileZ = -1;
    bool landed = false, fleeing = false;
    float fleeTime = 0;        // real seconds since it started fleeing
};

class VillageEvents {
public:
    VillageEvents();
    ~VillageEvents();
    void Update(Scene& scene, float dt, double gameHours);
    void Reset();                                     // new world or load: no raiders, no thief

    std::vector<Raider> raiders;
    std::unique_ptr<NPC> thief;                       // drawn like a villager while it is in the village
    // Raiders on this villager's plot: where to run to (false when the field is quiet).
    bool RaidOn(const std::string& ownerId, glm::vec3& at, glm::ivec2& tile) const;

    // Editor and tests: start one now.
    void SendCrows(Scene& scene, const std::string& ownerId = "", bool fox = false);
    void SendThief(Scene& scene);

    // Player deeds and prices.
    float Liking(const Scene& scene, const std::string& npcId) const;
    void Deed(Scene& scene, const std::string& npcId, float delta, const std::string& memory, int importance);
    // The player took a ripe crop at this tile: theft if it is a villager's plot and anyone saw.
    void PlayerHarvested(Scene& scene, int tileX, int tileZ);
    float SeedPriceFactor(const Scene& scene) const;  // > 1 when Godric dislikes the player
    float CropPriceFactor(const Scene& scene) const;  // < 1 when Godric dislikes the player
    bool MerchantRefuses(const Scene& scene) const;

    std::string status;                               // for the inspector: "Thief: stealing at Mara's farm"

private:
    void UpdateRaiders(Scene& scene, float dt, double gameHours);
    void UpdateThief(Scene& scene, float dt, double gameHours);
    void UpdateSocial(Scene& scene, float dt);
    void ScareRaiders(Scene& scene, const std::string& owner, const std::string& by);

    double nextRaidAt = -1;                           // game hours
    int thiefNight = -1;                              // day whose night was already decided
    double thiefAt = -1;                              // game hours the thief sets out (-1: not tonight)
    enum class ThiefPhase { Approach, Steal, Leave, Flee } phase = ThiefPhase::Approach;
    std::string victim;
    glm::ivec2 thiefTile{-1};
    glm::vec3 thiefExit{0};
    std::vector<glm::vec3> thiefRoute;
    int stolen = 0;
    float stealTimer = 0;                             // game hours at the current crop
    std::map<std::string, double> greetedAt;          // npc id -> real seconds of the last grumble or wave
    std::map<std::string, std::string> chatPairs;     // npc id -> partner, to notice new chats (gossip)
    double realTime = 0;
};
