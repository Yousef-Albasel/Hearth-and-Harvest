// The player's saved game: saves/game-save.json. Written only when the player picks Save in the
// Esc menu, read at start (and by Load in the menu). The village itself (buildings, plots, props)
// is rebuilt from assets/world/village.json every start, so the file holds only what changes in play.
// Not kept: what villagers were in the middle of (they plan again from where they stand), a
// conversation, and raiders on their way; villagers' memories live in village.db as before.
#include "Scene.h"
#include "Vendor/nlohmann/json.hpp"
#include <chrono>
#include <ctime>
#include <fstream>

using Json = nlohmann::json;

namespace {
constexpr int kSaveVersion = 2; // 2: seeds, crops and planted tiles per crop type
Json Vec(glm::vec3 v) { return Json::array({v.x, v.y, v.z}); }
glm::vec3 Vec(const Json& j, glm::vec3 fallback) {
    if (!j.is_array() || j.size() != 3) return fallback;
    return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
}
std::string Today() {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &t);
    char text[32];
    std::strftime(text, sizeof text, "%Y-%m-%d %H:%M", &local);
    return text;
}
}

bool Scene::SaveGame(std::string& message) {
    Json j;
    j["version"] = kSaveVersion;
    j["savedAt"] = Today();
    j["clock"] = {{"totalHours", clock.totalHours}, {"minutesPerDay", clock.minutesPerDay}, {"time", time}};
    const glm::vec2 look = player.GetLookAngles();
    Json seeds = Json::object(), crops = Json::object();
    for (int i = 0; i < CropTypeCount; ++i) { seeds[CropName(i)] = purse.seeds[i]; crops[CropName(i)] = purse.crops[i]; }
    j["player"] = {{"position", Vec(player.GetPosition())}, {"look", {look.x, look.y}},
                   {"coins", purse.money}, {"seeds", seeds}, {"crops", crops}, {"seedInHand", CropName(purse.selected)}};
    Json villagers = Json::array();
    for (const auto& npc : npcs) {
        const auto& t = npc->GetTraits();
        Json needs = Json::array();
        for (float v : npc->GetNeeds().value) needs.push_back(v);
        villagers.push_back({{"id", npc->GetId()}, {"position", Vec(npc->GetPosition())}, {"yaw", npc->GetRotation()},
                             {"coins", t.money}, {"seeds", t.seeds}, {"crops", t.numCrops}, {"storedCrops", npc->GetStoredCrops()},
                             {"needs", needs}, {"chores", npc->GetChores().lastDone},
                             {"liking", dialogue.Relationship(npc->GetId())}});
    }
    j["villagers"] = villagers;
    // Farm soil: every tilled tile with its crop.
    const auto& terrain = farm.GetTerrain();
    const int n = terrain.GetNumTiles();
    Json tiles = Json::array();
    for (int z = 0; z < n; ++z) for (int x = 0; x < n; ++x) {
        const Tile* tile = terrain.GetTile(x, z);
        if (!tile || !tile->IsFarm()) continue;
        const auto& c = tile->crop;
        tiles.push_back({x, z, int(tile->type), c.growthTimer, c.waterLevel, c.timeSinceWatered, c.growthStage,
                         c.kind >= 0 ? CropName(c.kind) : ""});
    }
    j["farm"] = {{"gridSize", n}, {"tiles", tiles}};
    // A request the player has taken on (one still being asked is dropped: the talk isn't saved).
    if (quest.state == Quest::Accepted)
        j["quest"] = {{"npc", quest.npcId}, {"good", quest.good}, {"crop", CropName(quest.kind)}, {"amount", quest.amount}, {"reward", quest.reward}, {"until", quest.until}};
    j["nextQuestAt"] = nextQuestAt;

    std::error_code ec;
    std::filesystem::create_directories(savePath.parent_path(), ec);
    const auto temp = std::filesystem::path(savePath).concat(".tmp");
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) { message = "Could not write " + temp.string(); return false; }
        out << j.dump(1);
        if (!out) { message = "Could not write " + temp.string(); return false; }
    }
    std::filesystem::rename(temp, savePath, ec); // replace the old save only once the new one is complete
    if (ec) { message = "Could not save: " + ec.message(); return false; }
    dialogue.WriteState(*this);
    message = "Game saved (" + clock.Label() + ")";
    Log(message + " to " + savePath.string());
    return true;
}

bool Scene::LoadGame(std::string& message) {
    std::ifstream in(savePath, std::ios::binary);
    if (!in) { message = "No saved game yet"; return false; }
    Json j;
    try { j = Json::parse(in); } catch (const std::exception& e) { message = "The save is damaged: " + std::string(e.what()); Log(message); return false; }
    try {
        if (j.value("version", 0) > kSaveVersion) { message = "The save is from a newer version of the game"; return false; }
        // Everything restarts its plan; nobody holds a seat, follows or walks over.
        dialogue.Close(*this);
        StopFollowing("");
        quest = {}; offer = {}; tradeOpen = false;
        for (auto& owner : seatOwners) owner.clear();
        events.Reset();

        const Json& c = j.at("clock");
        clock.totalHours = c.value("totalHours", clock.totalHours);
        clock.minutesPerDay = c.value("minutesPerDay", clock.minutesPerDay);
        time = c.value("time", time);
        sky.SetTime(time);

        const Json& p = j.at("player");
        const Json look = p.value("look", Json::array({-90, 0}));
        const glm::vec3 position = Vec(p.value("position", Json()), player.GetPosition());
        player.Restore(position, {look[0].get<float>(), look[1].get<float>()});
        purse.money = p.value("coins", purse.money);
        // Per crop type ({"carrot": 3, ...}); saves from before crop types hold one number: corn.
        const auto stock = [](const Json& v, CropStock& out) {
            if (v.is_number_integer()) { out = {}; out[CropCorn] = std::max(0, v.get<int>()); return; }
            if (!v.is_object()) return;
            out = {};
            for (int i = 0; i < CropTypeCount; ++i) out[i] = std::max(0, v.value(CropName(i), 0));
        };
        if (p.contains("seeds")) stock(p["seeds"], purse.seeds);
        if (p.contains("crops")) stock(p["crops"], purse.crops);
        purse.selected = std::max(0, FindCrop(p.value("seedInHand", std::string("corn"))));

        for (const Json& v : j.value("villagers", Json::array())) {
            NPC* npc = FindNPC(v.value("id", ""));
            if (!npc) continue; // a villager whose persona was removed since
            npc->ClearJobs();
            const glm::vec3 at = Vec(v.value("position", Json()), npc->GetPosition());
            npc->SetTransform(at, v.value("yaw", npc->GetRotation()), npc->GetScale());
            auto& t = npc->EditTraits();
            t.money = std::max(0, v.value("coins", t.money));
            t.seeds = std::max(0, v.value("seeds", t.seeds));
            t.numCrops = std::max(0, v.value("crops", t.numCrops));
            npc->SetStoredCrops(v.value("storedCrops", npc->GetStoredCrops()));
            const Json needs = v.value("needs", Json::array());
            for (int i = 0; i < NeedCount && i < int(needs.size()); ++i) npc->GetNeeds().value[i] = std::clamp(needs[i].get<float>(), 0.0f, 1.0f);
            if (v.contains("chores")) npc->GetChores().lastDone = v["chores"].get<std::map<std::string, double>>();
            if (v.contains("liking")) dialogue.SetRelationship(npc->GetId(), std::clamp(v["liking"].get<float>(), -1.0f, 1.0f));
        }

        const Json& f = j.at("farm");
        if (f.value("gridSize", 0) == farm.GetTerrain().GetNumTiles()) {
            for (const Json& t : f.value("tiles", Json::array())) {
                CropState crop;
                crop.growthTimer = t.at(3).get<float>();
                crop.waterLevel = t.at(4).get<float>();
                crop.timeSinceWatered = t.at(5).get<float>();
                crop.growthStage = t.at(6).get<int>();
                crop.kind = t.size() > 7 ? FindCrop(t.at(7).get<std::string>()) : -1;
                if (crop.kind >= 0) crop.growthTime = economy.crops[crop.kind].stageHours;
                const int type = t.at(2).get<int>();
                if (type < int(TileType::Plot) || type > int(TileType::Withered)) continue;
                farm.RestoreTile(t.at(0).get<int>(), t.at(1).get<int>(), TileType(type), crop);
            }
        } else Log("Saved farm is from a different map size; crops start fresh.");

        if (j.contains("quest")) {
            const Json& q = j["quest"];
            if (FindNPC(q.value("npc", ""))) {
                quest.state = Quest::Accepted;
                quest.npcId = q.value("npc", "");
                quest.good = q.value("good", "crops");
                quest.kind = std::max(0, FindCrop(q.value("crop", std::string("corn"))));
                quest.amount = q.value("amount", 1);
                quest.reward = q.value("reward", 0);
                quest.until = q.value("until", clock.totalHours + 10);
            }
        }
        nextQuestAt = j.value("nextQuestAt", clock.totalHours + 2);
        collidersDirty = true;
        message = "Welcome back: " + clock.Label() + " (saved " + j.value("savedAt", std::string("earlier")) + ")";
        Log("Loaded the saved game from " + savePath.string());
        return true;
    } catch (const std::exception& e) {
        message = "Could not load the save: " + std::string(e.what());
        Log(message);
        return false;
    }
}
