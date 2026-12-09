#include "Activities.h"
#include "Vendor/nlohmann/json.hpp"
#include <algorithm>
#include <fstream>
#include <stdexcept>

static ActivityLibrary Defaults() {
    ActivityLibrary lib;
    ActivityKind bench; bench.id = "bench"; bench.label = "Rest on a bench"; bench.seated = true; bench.hours = .8f;
    bench.clips = {"Sitting Idle"}; bench.fills[NeedEnergy] = .25f; bench.fills[NeedFun] = .12f;
    lib.kinds[bench.id] = bench;
    lib.jobClips["Water"] = {"Plant"};
    lib.jobClips["Harvest"] = {"Plant"};
    return lib;
}

ActivityLibrary LoadActivities(const std::filesystem::path& file, std::string& error) {
    try {
        std::ifstream in(file);
        if (!in) throw std::runtime_error("cannot open " + file.string());
        const auto j = nlohmann::json::parse(in);
        ActivityLibrary lib;
        const auto strings = [](const nlohmann::json& a) {
            std::vector<std::string> out;
            for (const auto& s : a) out.push_back(s.get<std::string>());
            return out;
        };
        for (const auto& [id, k] : j.at("kinds").items()) {
            ActivityKind kind;
            kind.id = id;
            kind.label = k.value("label", id);
            if (k.contains("clips")) kind.clips = strings(k.at("clips"));
            kind.seated = k.value("seated", false);
            kind.hours = std::clamp(k.value("hours", kind.hours), .05f, 12.0f);
            if (k.contains("fills"))
                for (const auto& [need, amount] : k.at("fills").items()) {
                    const int n = FindNeed(need);
                    if (n < 0) throw std::invalid_argument("unknown need " + need + " in " + id);
                    kind.fills[n] = std::clamp(amount.get<float>(), -1.0f, 1.0f);
                }
            kind.money = k.value("money", 0.0f);
            kind.chore = k.value("chore", std::string());
            kind.choreEvery = std::max(0.0f, k.value("every", 0.0f));
            kind.prop = k.value("prop", std::string());
            if (k.contains("open")) {
                kind.openFrom = std::clamp(k.at("open").at(0).get<float>(), 0.0f, 24.0f);
                kind.openUntil = std::clamp(k.at("open").at(1).get<float>(), kind.openFrom, 24.0f);
            }
            lib.kinds[id] = std::move(kind);
        }
        if (j.contains("jobs"))
            for (const auto& [key, clips] : j.at("jobs").items()) lib.jobClips[key] = strings(clips);
        if (j.contains("jobProps"))
            for (const auto& [key, prop] : j.at("jobProps").items()) lib.jobProps[key] = prop.get<std::string>();
        if (j.contains("props"))
            for (const auto& [id, p] : j.at("props").items()) {
                if (!p.is_object()) continue; // "_comment" entries
                HandProp prop;
                prop.model = p.at("model").get<std::string>();
                prop.side = p.value("side", prop.side) == "L" ? "L" : "R";
                prop.grip = p.value("grip", prop.grip);
                prop.length = std::clamp(p.value("length", prop.length), .02f, 5.0f);
                prop.gripAt = std::clamp(p.value("gripAt", prop.gripAt), 0.0f, 1.0f);
                prop.head = p.value("head", prop.head);
                prop.headEnd = p.value("headEnd", 1) < 0 ? -1 : 1;
                prop.roll = p.value("roll", 0.0f);
                if (p.contains("butt") && p.contains("tip")) {
                    const auto v = [&](const char* k) { return glm::vec3(p[k][0].get<float>(), p[k][1].get<float>(), p[k][2].get<float>()); };
                    prop.butt = v("butt"); prop.tip = v("tip");
                    prop.hasShaft = glm::length(prop.tip - prop.butt) > 1e-4f;
                }
                lib.props[id] = prop;
            }
        return lib;
    } catch (const std::exception& e) {
        error = e.what();
        return Defaults();
    }
}
