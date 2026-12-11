// Villagers' requests: now and then a villager walks up to the player and asks for something (a few
// crops or seeds) for coins. Saying yes takes the job. From then on the player's inventory decides: talking
// to the villager while carrying the goods hands them over (QuestHandIn), whatever the words. Without them,
// the model sorts what the player's words mean for the request (ai::QuestIntentPrompt) and the villager is
// told how things stand (QuestIntentHeard), so it never thanks the player for goods they don't have.
// The villager's prompt carries the request and its state (QuestFacts).
// The villager's words come from the model (ai::ApproachPrompt); everything else is decided here.
#include "Scene.h"
#include <algorithm>
#include <cmath>
#include <cctype>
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

// "carry none", "carry only 2 pumpkins"
std::string Carry(int have, const std::string& good, int kind) {
    return have == 0 ? std::string("carry none") : "carry only " + Goods(have, good, kind);
}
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
        const std::string deal = Goods(quest.amount, quest.good, quest.kind) + " for " + std::to_string(quest.reward) + " coins";
        dialogue.RememberDeed(*this, npc.GetId(), "the traveller agreed to bring you " + deal, 4);
        dialogue.TellVillager("The traveller just agreed to bring you " + deal + ". They will come back with them.");
    } else {
        dialogue.AdjustRelationship(npc.GetId(), -.03f);
        dialogue.RememberDeed(*this, npc.GetId(), "the traveller turned down your request for " + Goods(quest.amount, quest.good, quest.kind), 3);
        dialogue.TellVillager("The traveller just turned down your request. You no longer expect anything from them.");
        EndQuest("You turn down " + npc.GetTraits().name + "'s request");
    }
}

bool Scene::QuestWaiting(const NPC& npc) const {
    return quest.npcId == npc.GetId() && quest.state == Quest::Accepted && !quest.handedOver;
}

std::string Scene::QuestGoods() const { return Goods(quest.amount, quest.good, quest.kind); }

int Scene::QuestCarried() const { return (quest.good == "crops" ? purse.crops : purse.seeds)[quest.kind]; }

std::string Scene::QuestFacts(const NPC& npc) {
    if (!QuestWaiting(npc)) return "";
    const std::string goods = QuestGoods();
    const int have = QuestCarried();
    const int hoursLeft = std::max(1, int(std::ceil(quest.until - clock.totalHours)));
    std::string s = "Your request to the traveller: you asked them to bring you " + goods + " for " + std::to_string(quest.reward) +
                    " coins, and they agreed. They have " + std::to_string(hoursLeft) + " hours left. ";
    if (have >= quest.amount)
        s += "They carry the " + goods + " now.";
    else
        s += "They " + Carry(have, quest.good, quest.kind) + ", so the request is not done yet and they can't hand the " + goods +
             " over. Don't say you got them.";
    return s;
}

std::string Scene::QuestHandIn(NPC& npc) {
    if (!QuestWaiting(npc) || QuestCarried() < quest.amount) return "";
    const std::string goods = QuestGoods();
    const int reward = quest.reward; // EndQuest clears the request
    quest.handedOver = true;
    (quest.good == "crops" ? purse.crops : purse.seeds)[quest.kind] -= quest.amount;
    purse.money += quest.reward;
    auto& t = npc.EditTraits();
    if (quest.good == "crops") t.numCrops += quest.amount; else t.seeds += quest.amount;
    t.money = std::max(0, t.money - quest.reward);
    dialogue.AdjustRelationship(npc.GetId(), .15f);
    dialogue.RememberDeed(*this, npc.GetId(), "the traveller brought you the " + goods + " you asked for, and you paid them " + std::to_string(reward) + " coins", 6);
    dialogue.AddNote("(You hand " + npc.GetTraits().name + " the " + goods + ". " + npc.GetTraits().name + " pays you " + std::to_string(reward) + " coins.)");
    EndQuest("Request done: " + npc.GetTraits().name + " paid you " + std::to_string(reward) + " coins");
    return "The traveller has just come to you and handed you the " + goods + " you asked for, and you paid them " + std::to_string(reward) +
           " coins. Your request is done. Thank them; don't give or pay anything more.";
}

std::string Scene::QuestIntentHeard(NPC& npc, ai::QuestIntent intent) {
    if (!QuestWaiting(npc)) return "";
    const std::string goods = QuestGoods();
    const std::string carry = Carry(QuestCarried(), quest.good, quest.kind);
    const int hoursLeft = std::max(1, int(std::ceil(quest.until - clock.totalHours)));
    if (intent != ai::QuestIntent::Never) quest.doubted = false;
    switch (intent) {
    case ai::QuestIntent::Give:
        return "The traveller talks as if they brought your " + goods + ", but they " + carry +
               ". Nothing changes hands and you pay nothing; tell them so. Your request still stands.";
    case ai::QuestIntent::NotYet:
        return "The traveller hasn't brought your " + goods + " yet (they " + carry + ") and says they will bring them later. They have " +
               std::to_string(hoursLeft) + " hours left. Your request still stands; nothing changes hands.";
    case ai::QuestIntent::Ask:
        return QuestFacts(npc);
    case ai::QuestIntent::Never:
        // Twice, to be sure: a misheard "not yet" must not throw the job away.
        if (!quest.doubted) {
            quest.doubted = true;
            return "The traveller sounds as if they won't bring your " + goods + " after all. Ask them if they mean it; your request "
                   "still stands for now.";
        }
        dialogue.AdjustRelationship(npc.GetId(), -.05f);
        dialogue.RememberDeed(*this, npc.GetId(), "the traveller agreed to bring you " + goods + ", then told you they won't after all", 4);
        EndQuest("You call off " + npc.GetTraits().name + "'s request");
        return "The traveller just told you they won't bring your " + goods + " after all. Your request is off; you no longer expect "
               "anything from them.";
    default:
        return "";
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
    // Handing the goods over happens in the talk itself (QuestHandIn, from Dialogue::Send).
}
