#pragma once
#include <algorithm>
#include <cctype>
#include <string>

// The crops the village grows. Each has its own seeds and harvest, growth speed and prices
// (assets/world/market.json "crops"). Saves and conversation use the names, never the numbers.
// New types go at the end: the order is only used in memory, but keep the old ones where they are.
enum CropType { CropWheat, CropCorn, CropCarrot, CropPumpkin, CropTurnip, CropMelon, CropCabbage, CropTypeCount };

inline const char* CropName(int type) {     // "carrot": one plant, the seed's name
    static const char* names[CropTypeCount] = {"wheat", "corn", "carrot", "pumpkin", "turnip", "melon", "cabbage"};
    return type >= 0 && type < CropTypeCount ? names[type] : "crop";
}
inline const char* CropPlural(int type) {   // "carrots": what a harvest is called
    static const char* names[CropTypeCount] = {"wheat", "corn", "carrots", "pumpkins", "turnips", "melons", "cabbages"};
    return type >= 0 && type < CropTypeCount ? names[type] : "crops";
}
// "a carrot" but "some wheat": crops counted one by one.
inline bool CropCountable(int type) { return type != CropWheat && type != CropCorn; }
inline std::string CropLabel(int type) {    // "Carrot"
    std::string s = CropName(type);
    if (!s.empty()) s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}
// The crop a word or phrase names ("pumpkins", "carrot seeds", "some wheat"); -1 when none.
inline int FindCrop(const std::string& text) {
    std::string t = text;
    std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    for (int i = 0; i < CropTypeCount; ++i) if (t.find(CropName(i)) != std::string::npos) return i;
    if (t.find("maize") != std::string::npos) return CropCorn;
    return -1;
}

// A count per crop type: seeds or harvested crops in a purse.
struct CropStock {
    int count[CropTypeCount] = {};
    int& operator[](int type) { return count[std::clamp(type, 0, CropTypeCount - 1)]; }
    int operator[](int type) const { return count[std::clamp(type, 0, CropTypeCount - 1)]; }
    int Total() const { int n = 0; for (int c : count) n += c; return n; }
    int Most() const { int best = 0; for (int i = 1; i < CropTypeCount; ++i) if (count[i] > count[best]) best = i; return best; }
    // Takes up to n of `type` (any type, largest piles first, when -1); returns how many were taken.
    int Take(int n, int type = -1) {
        int taken = 0;
        while (taken < n) {
            const int from = type >= 0 ? std::min(type, CropTypeCount - 1) : Most();
            if (count[from] <= 0) break;
            --count[from]; ++taken;
        }
        return taken;
    }
};

// What each crop costs and how fast it grows (assets/world/market.json "crops").
struct CropInfo {
    int seedPrice = 2, sellPrice = 5;
    float stageHours = 6;            // game hours per growth stage (three stages to ripe)
};
