#pragma once
#include <algorithm>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

// The rectangle of tiles an NPC farms. Tile coordinates, not world units.
struct FarmPlot {
    int x = 0, z = 0, width = 0, height = 0;
    bool Empty() const { return width <= 0 || height <= 0; }
    bool Contains(int tx, int tz) const { return tx >= x && tz >= z && tx < x + width && tz < z + height; }
};

// The asset supplies starting values. Each NPC then owns its live copy.
struct NPCTraits {
    std::string name = "Farmer", persona = "A village farmer.";
    int money = 0, numCrops = 0, seeds = 10;
    std::string model = "peasant_1";
    FarmPlot farm;
    std::string role = "farmer";   // "farmer" (gets a farmstead), "tavern_keeper" or "merchant" (no farm)
    std::string leisure = "plaza"; // favourite evening: "plaza", "tavern" or "home"
    // Character for the language model (optional in the persona file). Each 0..1.
    struct Personality { float greed = .3f, honesty = .7f, friendliness = .6f, courage = .5f; } personality;
    std::string backstory;         // a few sentences of history the villager can talk about
    std::string speech;            // how they talk: "short and gruff", "warm, uses farm sayings"...
    // A few exchanges in their voice, with what they did (tier 2 actions: say_only, go_to, refuse...).
    struct Example { std::string player, say, action = "say_only", target; int amount = 0; };
    std::vector<Example> examples;
    // Optional needs weights for the planner, 0.2..3 (hunger, energy, social, fun, money; default
    // from the traits above), and activities the villager enjoys ("fish", "bench", "tavern", "chat").
    std::map<std::string, float> drives;
    std::vector<std::string> likes;
    bool IsFarmer() const { return role == "farmer"; }
    bool IsKeeper() const { return role == "tavern_keeper"; }
    bool IsMerchant() const { return role == "merchant"; }

    bool Valid() const {
        return name.size() <= 128 && name.find_first_not_of(" \r\n\t") != std::string::npos &&
            persona.size() <= 2048 && persona.find_first_not_of(" \r\n\t") != std::string::npos &&
            money >= 0 && numCrops >= 0 && seeds >= 0 && !model.empty() && model.size() <= 64 &&
            farm.x >= 0 && farm.z >= 0 && farm.width >= 0 && farm.height >= 0 &&
            farm.width <= 128 && farm.height <= 128 &&
            (role == "farmer" || role == "tavern_keeper" || role == "merchant") &&
            (leisure == "plaza" || leisure == "tavern" || leisure == "home") &&
            backstory.size() <= 2048 && speech.size() <= 256 && examples.size() <= 8 &&
            drives.size() <= 8 && likes.size() <= 16 &&
            std::all_of(drives.begin(), drives.end(), [](const auto& d) { return d.second >= .2f && d.second <= 3; });
    }
};

NPCTraits LoadNPCPersona(const std::filesystem::path& file);
