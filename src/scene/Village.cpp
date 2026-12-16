#include "Village.h"
#include "environment/PropModels.h"
#include "Vendor/nlohmann/json.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <stdexcept>

using Json = nlohmann::json;

namespace {
constexpr float Pi = 3.14159265f;

Json ReadJson(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in) throw std::runtime_error("Cannot open " + file.string());
    return Json::parse(in);
}

// Unit vector in tile space (x, z) for a compass direction. North is -z.
glm::vec2 Direction(const std::string& name) {
    if (name == "north") return {0, -1};
    if (name == "east") return {1, 0};
    if (name == "south") return {0, 1};
    if (name == "west") return {-1, 0};
    throw std::runtime_error("Unknown path direction: " + name);
}
// The right-hand side when walking out along a path (north -> east, east -> south...).
glm::vec2 RightOf(glm::vec2 f) { return {-f.y, f.x}; }

// Yaw that turns the model's +x axis along v (fences run along their x axis).
float YawAlong(glm::vec2 v) { return std::atan2(-v.y, v.x); }
// Yaw that turns the model's front (+z) towards v (houses face the path).
float YawFacing(glm::vec2 v) { return std::atan2(v.x, v.y); }

struct Context {
    int grid = 48;
    float tileSize = 2;
    glm::vec2 center{24, 24}; // tile-space corner coordinates of the village center
    std::map<std::string, PropCatalogEntry> catalog;
    PropModels* models = nullptr;

    glm::vec3 World(glm::vec2 tile) const {
        return {(tile.x - grid * .5f) * tileSize, 0, (tile.y - grid * .5f) * tileSize};
    }
    // fitWidth > 0 overrides the catalog size (fence segments stretch to fit their edge).
    // A placed model raised "lift" world units above the ground (food on a counter, a mug on a table).
    world::Prop Lifted(world::Prop prop, const Json& entry) const {
        prop.position.y = std::clamp(entry.value("lift", 0.0f), 0.0f, 20.0f);
        return prop;
    }
    world::Prop Make(const std::string& name, glm::vec2 tile, float yaw, float fitWidth = 0) const {
        const auto it = catalog.find(name);
        if (it == catalog.end()) throw std::runtime_error("Village uses unknown model: " + name);
        const auto& entry = it->second;
        const float scale = fitWidth > 0 ? models->ScaleToFit(entry.model, fitWidth, 0) :
            models->ScaleToFit(entry.model, entry.width, entry.height);
        return {{}, entry.model, World(tile), yaw, scale};
    }
};

std::map<std::string, PropCatalogEntry> ReadCatalog(const Json& j) {
    std::map<std::string, PropCatalogEntry> catalog;
    for (const auto& [name, m] : j.at("models").items()) {
        PropCatalogEntry entry{name, m.at("path").get<std::string>(), m.value("width", 0.0f), m.value("height", 0.0f),
            m.value("blocks", std::string()), std::clamp(m.value("sway", 0.0f), 0.0f, 2.0f)};
        if (!world::ValidPropModel(entry.model)) throw std::runtime_error("Invalid model path for " + name);
        if (m.contains("light")) {
            const auto& l = m.at("light");
            const auto vec = [&](const char* key, glm::vec3 fallback) {
                if (!l.contains(key)) return fallback;
                const auto& a = l.at(key);
                return glm::vec3(a.at(0).get<float>(), a.at(1).get<float>(), a.at(2).get<float>());
            };
            entry.light.color = glm::clamp(vec("color", entry.light.color), 0.0f, 1.0f);
            entry.light.radius = std::clamp(l.value("radius", 8.0f), 0.0f, 40.0f);
            entry.light.intensity = std::clamp(l.value("intensity", 1.0f), 0.0f, 10.0f);
            entry.light.offset = vec("offset", entry.light.offset);
            entry.light.glow = std::clamp(l.value("glow", 1.0f), 0.0f, 5.0f);
        }
        for (const auto& r : m.value("spots", Json::array())) {
            PropCatalogEntry::SpotRule rule;
            rule.kind = r.at("kind").get<std::string>();
            rule.at = {r.at("at").at(0).get<float>(), r.at("at").at(1).get<float>()};
            rule.faceModel = !r.contains("yawDeg");
            rule.yawDeg = r.value("yawDeg", 0.0f);
            entry.spots.push_back(rule);
        }
        // Walk-in buildings: the sidecar written with the model (wall boxes, the door model and its hinge).
        // The door model sits next to the shell. A missing or broken sidecar leaves the house solid.
        if (m.contains("walkIn")) {
            try {
                const std::string sidecar = m.at("walkIn").get<std::string>();
                if (sidecar.find("..") != std::string::npos || sidecar.find(':') != std::string::npos)
                    throw std::runtime_error("Invalid walkIn path");
                const Json w = ReadJson(std::filesystem::path("../assets") / sidecar);
                const auto slash = entry.model.rfind('/');
                const std::string folder = slash == std::string::npos ? std::string() : entry.model.substr(0, slash + 1);
                const auto& d = w.at("door");
                const std::string door = folder + d.at("model").get<std::string>();
                if (!world::ValidPropModel(door)) throw std::runtime_error("Invalid door model");
                const auto& h = d.at("hinge");
                entry.walkIn.hinge = {h.at(0).get<float>(), h.at(1).get<float>(), h.at(2).get<float>()};
                entry.walkIn.openDeg = std::clamp(d.value("openDeg", 100.0f), -180.0f, 180.0f);
                for (const auto& b : w.at("wallColliders"))
                    entry.walkIn.walls.push_back({b.at(0).get<float>(), b.at(1).get<float>(), b.at(2).get<float>(), b.at(3).get<float>()});
                for (const auto& b : w.value("beds", Json::array())) {
                    PropCatalogEntry::WalkIn::Bed bed;
                    bed.at = {b.at("at").at(0).get<float>(), b.at("at").at(1).get<float>(), b.at("at").at(2).get<float>()};
                    if (b.contains("head")) bed.head = {b.at("head").at(0).get<float>(), b.at("head").at(1).get<float>()};
                    entry.walkIn.beds.push_back(bed);
                }
                entry.walkIn.door = door;
            } catch (const std::exception&) { entry.walkIn = {}; }
        }
        if (m.contains("rotor")) {
            try {
                const std::string sidecar = m.at("rotor").get<std::string>();
                if (sidecar.find("..") != std::string::npos || sidecar.find(':') != std::string::npos)
                    throw std::runtime_error("Invalid rotor path");
                const auto& r = ReadJson(std::filesystem::path("../assets") / sidecar).at("rotor");
                const auto slash = entry.model.rfind('/');
                const std::string folder = slash == std::string::npos ? std::string() : entry.model.substr(0, slash + 1);
                const std::string part = folder + r.at("model").get<std::string>();
                if (!world::ValidPropModel(part)) throw std::runtime_error("Invalid rotor model");
                const auto vec = [&](const char* key, glm::vec3 fallback) {
                    if (!r.contains(key)) return fallback;
                    const auto& a = r.at(key);
                    return glm::vec3(a.at(0).get<float>(), a.at(1).get<float>(), a.at(2).get<float>());
                };
                entry.rotor.pivot = vec("pivot", glm::vec3(0));
                entry.rotor.axis = vec("axis", glm::vec3(0, 0, 1));
                entry.rotor.rpm = std::clamp(r.value("rpm", 5.0f), -60.0f, 60.0f);
                entry.rotor.model = part;
            } catch (const std::exception&) { entry.rotor = {}; }
        }
        catalog[name] = entry;
    }
    return catalog;
}

// Preferred fence segment length (world units), shared by farmsteads and the player's plots.
float FenceSegment(const Json& j) {
    return j.contains("farmsteads") ? j.at("farmsteads").value("fenceSegment", 6.0f) : 6.0f;
}

// Deterministic hash in [0, 1) for scatter decisions.
float Hash01(uint32_t a, uint32_t b, uint32_t seed) {
    uint32_t h = a * 73856093u ^ b * 19349663u ^ seed * 83492791u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
    return float(h & 0xffffff) / float(0x1000000);
}

// Scatter entries place nature props (trees, rocks, bushes, flowers) by rule:
//   zone: {"ring":[inner, outer]} tiles from the center, {"rect":{"at":[x,z],"half":[hx,hz]}},
//         {"circle":{"at":[x,z],"radius":r}} or {"line":{"from":[x,z],"to":[x,z]}} (offsets from the center)
//   spacing: grid cell in tiles; density: chance a cell gets an item; jitter: 0..1 of a cell
//   models: picked per cell; seed: makes the layout repeatable; scale: [min, max] size variation
// Candidates are rejected on paths, water, farm plots (plus clearance) and near buildings,
// so a zone can overlap the village and only the free ground gets filled.
void Scatter(const Context& c, const Json& entries, const std::vector<char>& isPath,
    const std::vector<char>& isWater, VillageLayout& v) {
    // Buildings and fences (catalog "footprint") as rotated rectangles in world units.
    struct Box { glm::vec2 center, half; float yaw; };
    std::vector<Box> boxes;
    for (const auto& prop : v.props) {
        bool blocks = false;
        for (const auto& [name, entry] : c.catalog) if (entry.model == prop.model) blocks = entry.blocks == "footprint";
        if (blocks) boxes.push_back({{prop.position.x, prop.position.z}, c.models->HalfExtents(prop.model, prop.scale), prop.yaw});
    }
    const auto nearBuilding = [&](glm::vec2 w, float clearance) {
        for (const auto& b : boxes) {
            const glm::vec2 d = w - b.center;
            const float cs = std::cos(b.yaw), sn = std::sin(b.yaw);
            const glm::vec2 local{d.x * cs - d.y * sn, d.x * sn + d.y * cs}; // inverse of the prop rotation
            if (std::abs(local.x) < b.half.x + clearance && std::abs(local.y) < b.half.y + clearance) return true;
        }
        return false;
    };
    const auto nearTile = [&](const std::vector<char>& mask, glm::vec2 t, int reach) {
        for (int dz = -reach; dz <= reach; ++dz) for (int dx = -reach; dx <= reach; ++dx) {
            const int x = int(std::floor(t.x)) + dx, z = int(std::floor(t.y)) + dz;
            if (x >= 0 && z >= 0 && x < c.grid && z < c.grid && mask[size_t(z) * c.grid + x]) return true;
        }
        return false;
    };
    const auto inPlot = [&](glm::vec2 t, float clearance) {
        for (const auto& s : v.farmsteads)
            if (t.x > s.plot.x - clearance && t.x < s.plot.x + s.plot.width + clearance &&
                t.y > s.plot.z - clearance && t.y < s.plot.z + s.plot.height + clearance) return true;
        for (const auto& p : v.playerPlots)
            if (t.x > p.x - clearance && t.x < p.x + p.width + clearance &&
                t.y > p.z - clearance && t.y < p.z + p.height + clearance) return true;
        return false;
    };
    const auto offset = [&](const Json& a) { return c.center + glm::vec2{a.at(0).get<float>(), a.at(1).get<float>()}; };
    // Zones marked "reserve" (rect or circle) keep later entries out, e.g. the forest stays out of the orchard.
    struct Reserved { glm::vec2 lo, hi, center; float radius; };
    std::vector<Reserved> reserved;
    const auto isReserved = [&](glm::vec2 t) {
        for (const auto& r : reserved)
            if (r.radius > 0 ? glm::length(t - r.center) < r.radius : (t.x > r.lo.x && t.y > r.lo.y && t.x < r.hi.x && t.y < r.hi.y)) return true;
        return false;
    };

    for (const auto& e : entries) {
        const auto models = e.at("models").get<std::vector<std::string>>();
        if (models.empty()) continue;
        const float spacing = std::max(e.value("spacing", 4.0f), .5f), density = e.value("density", 1.0f);
        const float jitter = e.value("jitter", .7f);
        const uint32_t seed = e.value("seed", 1u);
        const int pathClearance = e.value("pathClearance", 1);
        const float buildingClearance = e.value("buildingClearance", 2.0f) * c.tileSize;
        const auto scaleRange = e.value("scale", std::vector<float>{.85f, 1.15f});
        const auto& zone = e.at("zone");

        // Candidate points in tile space.
        std::vector<glm::vec2> points;
        if (zone.contains("line")) {
            const auto a = offset(zone.at("line").at("from")), b = offset(zone.at("line").at("to"));
            const int n = std::max(1, int(glm::length(b - a) / spacing));
            for (int i = 0; i <= n; ++i) {
                const glm::vec2 jit = (glm::vec2(Hash01(i, 1, seed), Hash01(i, 2, seed)) - .5f) * jitter;
                points.push_back(a + (b - a) * (float(i) / n) + jit);
            }
        } else {
            glm::vec2 lo(0), hi(float(c.grid));
            if (zone.contains("rect")) {
                const auto at = offset(zone.at("rect").at("at"));
                const glm::vec2 half{zone.at("rect").at("half").at(0).get<float>(), zone.at("rect").at("half").at(1).get<float>()};
                lo = at - half; hi = at + half;
            } else if (zone.contains("circle")) {
                const auto at = offset(zone.at("circle").at("at"));
                const float r = zone.at("circle").at("radius").get<float>();
                lo = at - r; hi = at + r;
            }
            for (int gz = 0; lo.y + gz * spacing < hi.y; ++gz) for (int gx = 0; lo.x + gx * spacing < hi.x; ++gx) {
                const glm::vec2 cell = lo + glm::vec2(gx, gz) * spacing;
                const glm::vec2 jit{Hash01(gx, gz * 2 + 1, seed), Hash01(gx, gz * 2 + 2, seed)};
                const glm::vec2 t = cell + spacing * (.5f + (jit - .5f) * jitter);
                if (t.x >= hi.x || t.y >= hi.y) continue;
                if (zone.contains("ring")) {
                    const float d = glm::length(t - c.center);
                    if (d < zone.at("ring").at(0).get<float>() || d > zone.at("ring").at(1).get<float>()) continue;
                } else if (zone.contains("circle")) {
                    if (glm::length(t - offset(zone.at("circle").at("at"))) > zone.at("circle").at("radius").get<float>()) continue;
                }
                points.push_back(t);
            }
        }

        for (size_t i = 0; i < points.size(); ++i) {
            const glm::vec2 t = points[i];
            if (isReserved(t)) continue;
            const uint32_t key = uint32_t(std::floor(t.x * 8)) * 4099u + uint32_t(std::floor(t.y * 8));
            if (Hash01(key, 3, seed) >= density) continue;
            if (t.x < .5f || t.y < .5f || t.x > c.grid - .5f || t.y > c.grid - .5f) continue;
            if (nearTile(isPath, t, pathClearance) || nearTile(isWater, t, 1) || inPlot(t, 1.5f)) continue;
            const glm::vec3 w = c.World(t);
            if (nearBuilding({w.x, w.z}, buildingClearance)) continue;
            const auto& name = models[size_t(Hash01(key, 4, seed) * models.size()) % models.size()];
            auto prop = c.Make(name, t, Hash01(key, 5, seed) * 2 * Pi);
            prop.scale *= scaleRange.at(0) + (scaleRange.at(1) - scaleRange.at(0)) * Hash01(key, 6, seed);
            v.props.push_back(prop);
        }
        if (e.value("reserve", false)) {
            if (zone.contains("rect")) {
                const auto at = offset(zone.at("rect").at("at"));
                const glm::vec2 half{zone.at("rect").at("half").at(0).get<float>(), zone.at("rect").at("half").at(1).get<float>()};
                reserved.push_back({at - half - 1.0f, at + half + 1.0f, at, 0});
            } else if (zone.contains("circle")) {
                const auto at = offset(zone.at("circle").at("at"));
                reserved.push_back({at, at, at, zone.at("circle").at("radius").get<float>() + 1});
            }
        }
    }
}
}

std::vector<PropCatalogEntry> LoadPropCatalog(const std::filesystem::path& file) {
    std::vector<PropCatalogEntry> result;
    try { for (auto& [name, entry] : ReadCatalog(ReadJson(file))) result.push_back(entry); }
    catch (const std::exception&) {}
    return result;
}

VillageLayout BuildVillage(const std::filesystem::path& file, const std::vector<std::string>& names, PropModels& models) {
    const Json j = ReadJson(file);
    Context c;
    c.models = &models;
    c.grid = j.at("map").at("gridSize").get<int>();
    c.tileSize = j.at("map").at("tileSize").get<float>();
    c.center = {j.at("center").at(0).get<float>(), j.at("center").at(1).get<float>()};
    c.catalog = ReadCatalog(j);
    if (c.grid < 8 || c.grid > 128 || c.grid * c.tileSize > 512) throw std::runtime_error("Village map size out of range");

    VillageLayout v;
    v.farm.gridSize = c.grid;
    v.farm.tileSize = c.tileSize;
    v.farm.tiles.assign(size_t(c.grid) * c.grid, Tile(TileType::Grass));
    // Blade count grows with map width, not area; raise density with the map to keep grass as thick.
    v.farm.foliage.grassDensity = j.at("map").value("grassDensity", v.farm.foliage.grassDensity);
    const auto inMap = [&](int x, int z) { return x >= 0 && z >= 0 && x < c.grid && z < c.grid; };

    // 1. Paths: straight strips from the center to the map edge, plus a square plaza.
    const auto& paths = j.at("paths");
    const float halfWidth = paths.value("halfWidth", 1.0f);
    const auto color = paths.at("color");
    const glm::vec3 pathColor{color.at(0).get<float>(), color.at(1).get<float>(), color.at(2).get<float>()};
    std::vector<std::string> directions = paths.at("directions").get<std::vector<std::string>>();
    if (directions.empty()) throw std::runtime_error("The village needs at least one path");
    const float plazaHalf = j.at("plaza").value("halfSize", 4.0f);
    const bool hasPlazaColor = j.at("plaza").contains("color");
    glm::vec3 plazaColor = pathColor;
    if (hasPlazaColor) { const auto& pc = j.at("plaza").at("color"); plazaColor = {pc.at(0).get<float>(), pc.at(1).get<float>(), pc.at(2).get<float>()}; }
    std::vector<char> isPath(size_t(c.grid) * c.grid, 0), isWater(size_t(c.grid) * c.grid, 0);
    // Ring roads ("rings" in paths): square loops round the center joining the straight paths,
    // halfSize tiles from the center (to the road's middle), halfWidth tiles each side.
    std::vector<glm::vec2> rings; // halfSize, halfWidth
    for (const auto& ring : paths.value("rings", Json::array()))
        rings.push_back({ring.at("halfSize").get<float>(), ring.value("halfWidth", halfWidth)});
    // Lanes ("lanes" in paths): straight strips between two points (tiles from the center), e.g. the
    // track from the ring road out to the player's homestead.
    struct Lane { glm::vec2 a, b; float half; };
    std::vector<Lane> lanes;
    const auto offsetOf = [&](const Json& a) { return c.center + glm::vec2{a.at(0).get<float>(), a.at(1).get<float>()}; };
    for (const auto& l : paths.value("lanes", Json::array()))
        lanes.push_back({offsetOf(l.at("from")), offsetOf(l.at("to")), l.value("halfWidth", halfWidth)});
    for (int z = 0; z < c.grid; ++z) for (int x = 0; x < c.grid; ++x) {
        const glm::vec2 d = glm::vec2(x + .5f, z + .5f) - c.center;
        bool path = std::abs(d.x) < plazaHalf && std::abs(d.y) < plazaHalf;
        for (const auto& name : directions) {
            const auto f = Direction(name);
            const float along = glm::dot(d, f), lateral = glm::dot(d, RightOf(f));
            if (along > 0 && std::abs(lateral) < halfWidth) path = true;
        }
        for (const auto& ring : rings)
            if (std::abs(std::max(std::abs(d.x), std::abs(d.y)) - ring.x) < ring.y) path = true;
        for (const auto& l : lanes) {
            const glm::vec2 p{x + .5f, z + .5f}, ab = l.b - l.a;
            const float t = std::clamp(glm::dot(p - l.a, ab) / std::max(glm::dot(ab, ab), 1e-4f), 0.0f, 1.0f);
            if (glm::length(p - (l.a + ab * t)) < l.half) path = true;
        }
        const bool plaza = std::abs(d.x) < plazaHalf && std::abs(d.y) < plazaHalf;
        if (path) {
            isPath[size_t(z) * c.grid + x] = 1;
            auto& tile = v.farm.tiles[size_t(z) * c.grid + x];
            tile.color = pathColor; tile.grassDensity = 0; // packed earth: no grass
            // The square is paved: cobbles, each tile a slightly different stone.
            if (plaza && hasPlazaColor) tile.color = plazaColor * (.9f + .18f * Hash01(uint32_t(x), uint32_t(z), 17u));
            tile.traversalCost = paths.value("traversalCost", 0.5f); // walkers prefer paths
        }
    }

    // Grass thins out next to paths (trampled verges); terrain colors blend across tile corners.
    for (int z = 0; z < c.grid; ++z) for (int x = 0; x < c.grid; ++x) {
        if (isPath[size_t(z) * c.grid + x]) continue;
        bool verge = false;
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx)
            if (inMap(x + dx, z + dz) && isPath[size_t(z + dz) * c.grid + x + dx]) verge = true;
        if (verge) v.farm.tiles[size_t(z) * c.grid + x].grassDensity *= paths.value("vergeGrass", .35f);
    }

    // Terrain relief: flat around the village, hills toward the map edges (world units).
    if (j.contains("terrain")) {
        const auto& t = j.at("terrain");
        v.farm.relief.flatRadius = t.value("flatRadius", 0.0f) * c.tileSize;
        v.farm.relief.hillHeight = t.value("hillHeight", 0.0f);
        v.farm.relief.seed = t.value("seed", 1u);
        for (const auto& f : t.value("flats", Json::array())) {
            const glm::vec3 w = c.World(offsetOf(f.at("at")));
            v.farm.relief.flats.push_back({w.x, w.z, std::clamp(f.at("radius").get<float>(), 0.0f, 64.0f) * c.tileSize});
        }
    }

    // Ponds: the ground dips into a basin under a water surface (see Pond in FarmState.h); the tiles
    // under the water are muddy, grassless and Blocked for walking.
    for (const auto& p : j.value("ponds", Json::array())) {
        const glm::vec2 at = c.center + glm::vec2{p.at("at").at(0).get<float>(), p.at("at").at(1).get<float>()};
        const float radius = p.at("radius").get<float>();
        const auto col = p.value("color", Json::array({.36f, .32f, .22f}));
        const glm::vec3 w = c.World(at);
        v.farm.relief.ponds.push_back({{w.x, w.z}, radius * c.tileSize});
        for (int z = 0; z < c.grid; ++z) for (int x = 0; x < c.grid; ++x) {
            // Every tile whose ground lies under (or just at) the water line.
            const glm::vec3 tw = c.World(glm::vec2(x + .5f, z + .5f));
            if (isPath[size_t(z) * c.grid + x] || v.farm.relief.ponds.back().Basin(tw.x, tw.z) > Pond::waterLevel + .1f) continue;
            auto& tile = v.farm.tiles[size_t(z) * c.grid + x];
            tile.type = TileType::Blocked;
            tile.color = {col.at(0).get<float>(), col.at(1).get<float>(), col.at(2).get<float>()};
            tile.grassDensity = 0;
            isWater[size_t(z) * c.grid + x] = 1;
        }
        if (p.contains("label")) v.labels.push_back({{}, p.at("label").get<std::string>(), c.World(at)});
    }

    // 2. Plaza props and labels, placed at tile offsets from the center.
    for (const auto& p : j.at("plaza").value("props", Json::array())) {
        const glm::vec2 at{p.at("at").at(0).get<float>(), p.at("at").at(1).get<float>()};
        v.props.push_back(c.Lifted(c.Make(p.at("model").get<std::string>(), c.center + at, p.value("yawDeg", 0.0f) * Pi / 180), p));
    }
    for (const auto& l : j.at("plaza").value("labels", Json::array())) {
        const glm::vec2 at{l.at("at").at(0).get<float>(), l.at("at").at(1).get<float>()};
        v.labels.push_back({{}, l.at("name").get<std::string>(), c.World(c.center + at)});
    }

    // 3. Landmarks: a model at (along, lateral) tiles in a path's frame; lateral > 0 is the right side.
    for (const auto& m : j.value("landmarks", Json::array())) {
        // Free placement: "at" (tiles from the center) facing "face" (a point, tiles from the center).
        if (m.contains("at")) {
            const glm::vec2 at = c.center + glm::vec2(m.at("at").at(0).get<float>(), m.at("at").at(1).get<float>());
            float yaw = glm::radians(m.value("yawDeg", 0.0f));
            if (m.contains("face")) {
                const glm::vec2 face = c.center + glm::vec2(m.at("face").at(0).get<float>(), m.at("face").at(1).get<float>());
                if (glm::length(face - at) > .01f) yaw = YawFacing(face - at);
            }
            v.props.push_back(c.Lifted(c.Make(m.at("model").get<std::string>(), at, yaw), m));
            if (m.contains("label")) v.labels.push_back({{}, m.at("label").get<std::string>(), c.World(at)});
            continue;
        }
        const auto f = Direction(m.at("path").get<std::string>()), r = RightOf(f);
        const float lateral = m.at("lateral").get<float>();
        const auto at = c.center + f * m.at("along").get<float>() + r * lateral;
        v.props.push_back(c.Make(m.at("model").get<std::string>(), at, YawFacing(lateral > 0 ? -r : r)));
        if (m.contains("label")) v.labels.push_back({{}, m.at("label").get<std::string>(), c.World(at)});
        if (m.value("storage", false)) {
            // Stand one tile in front of the building's door side (its front faces the path).
            const auto& prop = v.props.back();
            const glm::vec2 front = lateral > 0 ? -r : r;
            const float depth = c.models->HalfExtents(prop.model, prop.scale).y / c.tileSize;
            v.store = c.World(at);
            v.storeSpot = c.World(at + front * (depth + 1.0f));
        }
    }

    // Tavern: an inn beside a path (placed like a landmark) with an outdoor garden in front:
    // tables at (along, lateral) in the same path frame, each ringed by seats (stools), plus decor.
    if (j.contains("tavern")) {
        const auto& t = j.at("tavern");
        const auto f = Direction(t.at("path").get<std::string>()), r = RightOf(f);
        const float lateral = t.at("lateral").get<float>();
        const auto frame = [&](const Json& a) { return c.center + f * a.at(0).get<float>() + r * a.at(1).get<float>(); };
        const auto at = c.center + f * t.at("along").get<float>() + r * lateral;
        const glm::vec2 front = lateral > 0 ? -r : r; // the door side faces the path
        v.props.push_back(c.Make(t.at("model").get<std::string>(), at, YawFacing(front)));
        const auto& inn = v.props.back();
        const float depth = c.models->HalfExtents(inn.model, inn.scale).y / c.tileSize;
        v.tavern = c.World(at);
        v.tavernDoor = c.World(at + front * (depth + .8f));
        if (t.contains("label")) v.labels.push_back({{}, t.at("label").get<std::string>(), v.tavern});
        // The garden is packed earth like the paths: no grass between the tables.
        if (t.contains("yard")) {
            const auto& y = t.at("yard"); // [[along, lateral], [along, lateral]] corners
            const glm::vec2 a = frame(y.at(0)), b = frame(y.at(1));
            for (int z = int(std::floor(std::min(a.y, b.y))); z < int(std::ceil(std::max(a.y, b.y))); ++z)
            for (int x = int(std::floor(std::min(a.x, b.x))); x < int(std::ceil(std::max(a.x, b.x))); ++x) {
                if (!inMap(x, z)) continue;
                auto& tile = v.farm.tiles[size_t(z) * c.grid + x];
                tile.color = pathColor; tile.grassDensity = 0;
                tile.traversalCost = paths.value("traversalCost", 0.5f);
            }
        }
        const float seatRadius = t.value("seatRadius", .55f); // tiles from the table center
        for (const auto& table : t.value("tables", Json::array())) {
            const auto tile = frame(table);
            v.props.push_back(c.Make(t.at("table").get<std::string>(), tile, 0));
            v.tavernTables.push_back(c.World(tile));
            const glm::vec2 around[] = {f, -f, r, -r};
            for (const auto d : around) {
                const auto seat = tile + d * seatRadius;
                v.props.push_back(c.Make(t.at("seat").get<std::string>(), seat, YawFacing(-d)));
                v.tavernSeats.push_back({c.World(seat), c.World(tile)});
            }
        }
        for (const auto& d : t.value("decor", Json::array()))
            v.props.push_back(c.Lifted(c.Make(d.at("model").get<std::string>(), frame(d.at("at")), d.value("yawDeg", 0.0f) * Pi / 180), d));
    }

    // Routine places: offsets in tiles from the center.
    if (j.contains("places")) {
        const auto& p = j.at("places");
        const auto at = [&](const Json& a) { return c.center + glm::vec2{a.at(0).get<float>(), a.at(1).get<float>()}; };
        v.plaza = c.World(c.center);
        for (const auto& s : p.value("chat", Json::array())) v.chatSpots.push_back(c.World(at(s)));
        for (const auto& m : p.value("market", Json::array())) {
            v.marketSpots.push_back(c.World(at(m.at("at"))));
            v.marketLooks.push_back(c.World(at(m.at("look"))));
        }
        for (const auto& m : p.value("merchant", Json::array())) {
            v.merchantSpots.push_back(c.World(at(m.at("at"))));
            v.merchantLooks.push_back(c.World(at(m.at("look"))));
        }
        if (p.contains("merchantHome")) { // his own house: where he sleeps (else the inn)
            v.merchantDoor = c.World(at(p.at("merchantHome").at("door")));
            v.merchantHouse = c.World(at(p.at("merchantHome").at("house")));
            v.hasMerchantHome = true;
        }
    }

    // 3b. The player's own fields ("plots"): a tile rectangle from "from" to "to" (tiles from the
    //     center), tilled and ready to sow, ringed by a fence half a tile out with a gate of gateWidth
    //     tiles in the middle of the "gate" side (north, east, south or west).
    for (const auto& p : j.value("plots", Json::array())) {
        const glm::vec2 a = offsetOf(p.at("from")), b = offsetOf(p.at("to"));
        PlotBounds plot;
        plot.x = int(std::round(std::min(a.x, b.x))); plot.z = int(std::round(std::min(a.y, b.y)));
        plot.width = int(std::round(std::abs(b.x - a.x))); plot.height = int(std::round(std::abs(b.y - a.y)));
        if (plot.width < 1 || plot.height < 1 || !inMap(plot.x, plot.z) || !inMap(plot.x + plot.width - 1, plot.z + plot.height - 1))
            throw std::runtime_error("A player plot does not fit the map");
        for (int z = plot.z; z < plot.z + plot.height; ++z) for (int x = plot.x; x < plot.x + plot.width; ++x) {
            auto& tile = v.farm.tiles[size_t(z) * c.grid + x];
            if (tile.type != TileType::Grass) continue; // paths and water stay as they are
            tile.type = TileType::Plot;
            tile.ApplyDefaults(); // tilled soil color, no grass (setting the type alone kept the grass color)
        }
        v.playerPlots.push_back(plot);
        if (p.contains("label"))
            v.labels.push_back({{}, p.at("label").get<std::string>(), c.World({plot.x + plot.width * .5f, plot.z + plot.height * .5f})});
        if (!p.contains("fence")) continue;
        const auto fenceModel = p.at("fence").get<std::string>();
        const float gate = p.value("gateWidth", 2.0f);
        const std::string gateSide = p.value("gate", std::string("south"));
        const glm::vec2 lo{plot.x - .5f, plot.z - .5f}, hi{plot.x + plot.width + .5f, plot.z + plot.height + .5f};
        const auto edge = [&](glm::vec2 from, glm::vec2 to) { // tile-space endpoints
            const glm::vec2 delta = to - from;
            const float length = glm::length(delta) * c.tileSize;
            if (length < .01f) return;
            const int count = std::max(1, int(std::round(length / FenceSegment(j))));
            for (int k = 0; k < count; ++k)
                v.props.push_back(c.Make(fenceModel, from + delta * ((k + .5f) / count), YawAlong(delta), length / count));
        };
        const auto side = [&](const std::string& name, glm::vec2 from, glm::vec2 to) {
            if (name != gateSide) { edge(from, to); return; }
            const glm::vec2 mid = (from + to) * .5f, dir = glm::normalize(to - from);
            edge(from, mid - dir * (gate * .5f));
            edge(mid + dir * (gate * .5f), to);
        };
        side("north", {lo.x, lo.y}, {hi.x, lo.y});
        side("south", {lo.x, hi.y}, {hi.x, hi.y});
        side("west", {lo.x, lo.y}, {lo.x, hi.y});
        side("east", {hi.x, lo.y}, {hi.x, hi.y});
    }

    // 4. Farmsteads along the paths. Slot i uses path i % P on its right side, ring i / P:
    //    nearest ring first, so every path grows outwards evenly and quadrants never overlap.
    //    Across the path (lateral, in tiles from the path's center line):
    //      path | margin | house (houseDepth) | yard (plotGap) | plot (plotDepth)
    //    The fence rings the plot one half-tile out with a gate facing the house.
    const auto& fs = j.at("farmsteads");
    const float start = fs.at("start").get<float>(), spacing = fs.at("spacing").get<float>();
    const float margin = fs.value("margin", 1.0f), houseDepth = fs.at("houseDepth").get<float>();
    const float plotGap = fs.value("plotGap", 1.0f);
    const int plotWidth = fs.at("plotWidth").get<int>(), plotDepth = fs.at("plotDepth").get<int>();
    const float gateWidth = fs.value("gateWidth", 1.0f);
    const float fenceSegment = fs.value("fenceSegment", 6.0f); // preferred segment length, world units
    const auto houses = fs.at("houses").get<std::vector<std::string>>();
    const auto fence = fs.at("fence").get<std::string>();
    if (houses.empty()) throw std::runtime_error("Farmsteads need at least one house model");
    const auto crops = fs.value("crops", std::vector<std::string>{}); // what each farm grows, in order
    for (size_t i = 0; i < names.size(); ++i) {
        const auto f = Direction(directions[i % directions.size()]), r = RightOf(f);
        const float a = std::round(start + spacing * float(i / directions.size()));
        const auto frame = [&](float along, float lateral) { return c.center + f * along + r * lateral; };
        const float houseLateral = halfWidth + margin + houseDepth * .5f;
        const float plotNear = halfWidth + margin + houseDepth + plotGap;
        const float plotFar = plotNear + plotDepth;

        // Plot: an axis-aligned tile rectangle, because paths are cardinal.
        const auto p0 = frame(a - plotWidth * .5f, plotNear), p1 = frame(a + plotWidth * .5f, plotFar);
        Farmstead stead;
        stead.plot.x = int(std::round(std::min(p0.x, p1.x)));
        stead.plot.z = int(std::round(std::min(p0.y, p1.y)));
        stead.plot.width = int(std::round(std::abs(p1.x - p0.x)));
        stead.plot.height = int(std::round(std::abs(p1.y - p0.y)));
        if (!inMap(stead.plot.x, stead.plot.z) || !inMap(stead.plot.x + stead.plot.width - 1, stead.plot.z + stead.plot.height - 1))
            throw std::runtime_error("Farmstead " + std::to_string(i + 1) + " does not fit; raise map.gridSize in village.json");
        stead.home = c.World(frame(a, plotNear - .5f));
        stead.house = c.World(frame(a, houseLateral));
        stead.door = c.World(frame(a, halfWidth + margin * .5f));
        stead.labelName = names[i] + "'s farm";
        if (!crops.empty()) stead.crop = crops[i % crops.size()];
        v.labels.push_back({{}, stead.labelName, c.World(frame(a, (plotNear + plotFar) * .5f))});

        v.props.push_back(c.Make(houses[i % houses.size()], frame(a, houseLateral), YawFacing(-r)));
        // Fence: a ring half a tile outside the plot, each edge split into equal segments of about
        // fenceSegment units, with a gate of gateWidth tiles in the middle of the edge facing the house.
        const float lo = -plotWidth * .5f - .5f, hi = plotWidth * .5f + .5f, near = plotNear - .5f, far = plotFar + .5f;
        const auto edge = [&](glm::vec2 from, glm::vec2 to) { // (along, lateral) endpoints
            const auto delta = to - from;
            const float length = glm::length(delta) * c.tileSize;
            if (length < .01f) return;
            const int count = std::max(1, int(std::round(length / fenceSegment)));
            const auto dir = f * delta.x + r * delta.y;
            for (int k = 0; k < count; ++k) {
                const auto mid = from + delta * ((k + .5f) / count);
                v.props.push_back(c.Make(fence, frame(a + mid.x, mid.y), YawAlong(dir), length / count));
            }
        };
        edge({lo, near}, {-gateWidth * .5f, near});
        edge({gateWidth * .5f, near}, {hi, near});
        edge({lo, far}, {hi, far});
        edge({lo, near}, {lo, far});
        edge({hi, near}, {hi, far});
        // Decor: (along offset from the farmstead center, lateral tiles from the path center).
        for (const auto& d : fs.value("decor", Json::array()))
            v.props.push_back(c.Lifted(c.Make(d.at("model").get<std::string>(),
                frame(a + d.at("along").get<float>(), d.at("lateral").get<float>()), YawFacing(-r) + d.value("yawDeg", 0.0f) * Pi / 180), d));
        v.farmsteads.push_back(stead);
    }

    // 5. Nature: seeded jittered-grid scatter inside zones (see Scatter above).
    Scatter(c, j.value("scatter", Json::array()), isPath, isWater, v);

    // 6. Player starts on a path, looking back at the plaza.
    if (j.contains("player") && j.at("player").contains("at")) { // free placement, looking at "face"
        const auto& p = j.at("player");
        const glm::vec2 at = offsetOf(p.at("at"));
        v.playerStart = c.World(at);
        if (p.contains("face")) {
            const glm::vec2 d = offsetOf(p.at("face")) - at;
            if (glm::length(d) > .01f) v.playerYaw = std::atan2(d.y, d.x) * 180 / Pi;
        }
    } else if (j.contains("player")) {
        const auto f = Direction(j.at("player").at("path").get<std::string>());
        v.playerStart = c.World(c.center + f * j.at("player").at("along").get<float>());
        v.playerYaw = std::atan2(-f.y, -f.x) * 180 / Pi;
    }
    return v;
}
