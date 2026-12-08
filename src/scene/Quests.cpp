// Villagers' requests: now and then a villager walks up to the player and asks for something (a few
// crops or seeds) for coins. Saying yes takes the job; talking to them again with the goods hands it over.
// The villager's words come from the model (ai::ApproachPrompt); everything else is decided here.
#include "Scene.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace {
float Flat(glm::vec3 a, glm::vec3 b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }
std::mt19937& Rng() { static std::mt19937 r{std::random_device{}()}; return r; }
int Roll(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(Rng()); }
// "3 pumpkins", "2 carrot seeds", "1 wheat"
std::string Goods(int n, const std::string& good, int kind) {
    if (good == "seeds") return std::to_string(n) + " " + CropName(kind) + (n == 1 ? " seed" : " seeds");
    return std::to_string(n) + " " + (n == 1 ? CropName(kind) : CropPlural(kind));
}

constexpr float kAskFrom = 8, kAskUntil = 18;  // villagers come asking in the daytime
constexpr double kBetweenAsks = 2.5;           // game hours from one request to the next chance
constexpr double kWalkFor = 1.0;               // game hours a villager spends trying to reach the player
constexpr float kNoAskBelow = -.6f;            // villagers who hate the player don't come asking
}

std::string Scene::QuestText() {
    if (quest.state != Quest::Accepted) return "";
    const NPC* giver = FindNPC(quest.npcId);
    return giver ? "Bring " + giver->GetTraits().name + " " + Goods(quest.amount, quest.good, quest.kind) + " (" + std::to_string(quest.reward) + " coins)" : "";
}

void Scene::EndQuest(const std::string& why) {
    if (NPC* giver = FindNPC(quest.npcId); giver && giver->errand == "ask the traveller for help") giver->ClearJobs();
    if (!why.empty()) { Log(why); interactionMessage = why; messageTimer = 3; }
    quest = {};
    nextQuestAt = clock.totalHours + kBetweenAsks;
}

// The player's answer to a request (called from CarryOutActions with each of their lines to the giver).
void Scene::QuestAnswer(NPC& npc, const std::string& said) {
    if (quest.state != Quest::Asked || quest.npcId != npc.GetId()) return;
    if (ai::SaysYes(said)) {
        quest.state = Quest::Accepted;
        quest.until = clock.totalHours + 10;
        const std::string what = npc.GetTraits().name + " wants " + Goods(quest.amount, quest.good, quest.kind) + " for " + std::to_string(quest.reward) + " coins";
        Log("Request taken: " + what);
        interactionMessage = "Request: " + what; messageTimer = 4;
        dialogue.AddNote("(You agree to bring " + npc.GetTraits().name + " " + Goods(quest.amount, quest.good, quest.kind) + ".)");
    } else {
        dialogue.AdjustRelationship(npc.GetId(), -.03f);
        EndQuest("You turn down " + npc.GetTraits().name + "'s request");
    }
}

void Scene::StartQuest(NPC& npc) {
    quest = {};
    quest.npcId = npc.GetId();
    quest.good = npc.GetTraits().IsKeeper() || Roll(0, 1) ? "crops" : "seeds";
    // Something they don't grow themselves (the keeper wants anything for the kitchen).
    const auto& plot = npc.GetTraits().farm;
    const int own = npc.GetTraits().IsFarmer() && plot.width > 0 ? farm.CropTypeAt(plot.x + plot.width / 2, plot.z + plot.height / 2) : -1;
    do quest.kind = Roll(0, CropTypeCount - 1); while (quest.kind == own);
    quest.amount = Roll(2, 4);
    const auto& info = economy.crops[quest.kind];
    const int each = quest.good == "crops" ? info.sellPrice + 1 + info.sellPrice / 3 : info.seedPrice + 1; // over the market price
    quest.reward = std::min(npc.GetTraits().money, quest.amount * each + Roll(0, 2));
    quest.state = Quest::Walking;
    quest.until = clock.totalHours + kWalkFor;
    npc.ClearJobs();
    dialogue.LeaveChat(*this, npc.GetId());
    npc.errand = "ask the traveller for help";
    npc.SetPlanNote("wants " + Goods(quest.amount, quest.good, quest.kind) + " from the traveller");
    Log(npc.GetTraits().name + " comes to ask you for " + Goods(quest.amount, quest.good, quest.kind));
}

void Scene::UpdateQuests() {
    const float hour = clock.HourOfDay();
    NPC* giver = quest.npcId.empty() ? nullptr : FindNPC(quest.npcId);
    if (!quest.npcId.empty() && !giver) { quest = {}; return; }

    if (quest.state == Quest::None) {
        if (clock.totalHours < nextQuestAt || hour < kAskFrom || hour >= kAskUntil || dialogue.IsOpen() || tradeOpen || !dialogue.ModelReady()) return;
        nextQuestAt = clock.totalHours + .5; // look again in half an hour if nobody comes
        if (Roll(0, 2) != 0) return;
        std::vector<NPC*> free;
        for (auto& npc : npcs) {
            if (npc->IsHidden() || npc->OnErrand() || npc->IsChasing() || npc->IsSeated() || !dialogue.ChatPartner(npc->GetId()).empty()) continue;
            if (dialogue.Relationship(npc->GetId()) <= kNoAskBelow || npc->GetTraits().IsMerchant()) continue;
            if (const Job* doing = npc->CurrentActivity(); doing && doing->type == JobType::Serve) continue;
            if (Flat(npc->GetPosition(), player.GetPosition()) > 45) continue; // not across the whole map
            if (npc->GetTraits().money < 20) continue;                          // can't pay for help
            free.push_back(npc.get());
        }
        if (free.empty()) return;
        StartQuest(*free[size_t(Roll(0, int(free.size()) - 1))]);
        return;
    }

    if (quest.state == Quest::Walking) {
        if (clock.totalHours > quest.until || giver->IsHidden() || giver->IsChasing()) { EndQuest(""); return; }
        const glm::vec3 p = player.GetPosition();
        if (Flat(giver->GetPosition(), p) <= talkReach + .4f) {
            if (dialogue.IsOpen() || tradeOpen) return; // wait for the player to finish
            giver->ClearJobs();
            giver->errand = "ask the traveller for help";
            const std::string request = Goods(quest.amount, quest.good, quest.kind) + (quest.good == "crops" ? " from your harvest" : "");
            dialogue.OpenApproach(*this, *giver, ai::ApproachPrompt(dialogue.WorldFacts(*this, *giver), dialogue.Relationship(giver->GetId()),
                                                                     request, std::to_string(quest.reward) + " coins"));
            if (!dialogue.IsOpen()) { EndQuest(""); return; }
            quest.state = Quest::Asked;
            return;
        }
        // Walk toward the player, picking a new spot when they have moved on.
        glm::vec2 away(giver->GetPosition().x - p.x, giver->GetPosition().z - p.z);
        away = glm::length(away) > .01f ? glm::normalize(away) : glm::vec2(1, 0);
        const glm::vec3 spot{p.x + away.x * 1.5f, 0, p.z + away.y * 1.5f};
        const Job* now = giver->CurrentActivity();
        if (!now && !giver->GetJobs().empty()) now = &giver->GetJobs().front();
        if (now && Flat(now->spot, spot) < 2.0f) return;
        int tx, tz;
        if (!farm.GetTerrain().WorldToTile(spot.x, spot.z, tx, tz)) return;
        Job job;
        job.type = JobType::Visit;
        job.x = tx; job.z = tz;
        job.spot = spot;
        job.lookAt = p;
        job.hours = .25f;
        job.label = "Go and ask the traveller for help";
        std::vector<Job> jobs{job};
        giver->ClearJobs();
        DressJobs(*giver, jobs);
        giver->QueueJob(jobs[0]);
        giver->errand = "ask the traveller for help";
        return;
    }

    if (quest.state == Quest::Asked) {
        // No answer before the talk ends counts as a no.
        if (!dialogue.IsOpen() || dialogue.TalkingTo() != quest.npcId) EndQuest("You leave " + giver->GetTraits().name + " without an answer");
        return;
    }

    // Accepted: hand the goods over by talking to them; give up after a while.
    if (clock.totalHours > quest.until) {
        dialogue.AdjustRelationship(giver->GetId(), -.08f);
        dialogue.RememberDeed(*this, giver->GetId(), "the traveller promised you " + Goods(quest.amount, quest.good, quest.kind) + " and never brought them", 5);
        EndQuest("You never brought " + giver->GetTraits().name + " the " + (quest.good == "seeds" ? std::string(CropName(quest.kind)) + " seeds" : std::string(CropPlural(quest.kind))));
        return;
    }
    if (!dialogue.IsOpen() || dialogue.TalkingTo() != quest.npcId) return;
    int& have = (quest.good == "crops" ? purse.crops : purse.seeds)[quest.kind];
    if (have < quest.amount || quest.handedOver) return;
    quest.handedOver = true;
    have -= quest.amount;
    purse.money += quest.reward;
    auto& t = giver->EditTraits();
    if (quest.good == "crops") t.numCrops += quest.amount; else t.seeds += quest.amount;
    t.money = std::max(0, t.money - quest.reward);
    dialogue.AdjustRelationship(giver->GetId(), .15f);
    dialogue.RememberDeed(*this, giver->GetId(), "the traveller brought you the " + Goods(quest.amount, quest.good, quest.kind) +
                                                 " you asked for, and you paid " + std::to_string(quest.reward) + " coins", 6);
    dialogue.AddNote("(You hand over " + Goods(quest.amount, quest.good, quest.kind) + ". " + giver->GetTraits().name + " pays you " +
                     std::to_string(quest.reward) + " coins.)");
    EndQuest("Request done: " + giver->GetTraits().name + " paid you " + std::to_string(quest.reward) + " coins");
}
