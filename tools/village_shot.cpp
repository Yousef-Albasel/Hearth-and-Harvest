// Runs the real village in a hidden window for a while and saves pictures, so villager life
// (activities, props in hand, crows, the thief) can be checked without playing.
// Run from build:  bin\Debug\village-shot.exe <script>
// The script is one command per line:
//   hour 9.5                 set the clock
//   speed 2                  real minutes per game day while simulating (default: 2)
//   run 30                   simulate 30 real seconds (at 20 fps) and print what every villager does
//   crows [npc_id] / fox / thief    send trouble now
//   like npc_id 0.6          set a villager's liking for the player
//   player x z               move the player (world units)
//   loadworld [path]         load an editor world file (default saves/world.json), as the game does at start
//   shot out.png x y z  lx ly lz    picture from (x, y, z) looking at (lx, ly, lz)
//   perf 30 [talk]           render 1280x720 flat out for 30 real seconds and print frame times
//                            (talk: keep the conversation opened with "talk <name>" going)
//   ask Bram / talk Bram / say words / quest / prompt   a villager's request, a talk, its state, and the prompt the model got
#include "Vendor/Window.h"
#include "Vendor/Camera.h"
#include "Renderer.h"
#include "scene/Scene.h"
#include <cstdio>
#include <crtdbg.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <exception>
#include <chrono>
#include <thread>
#include <map>
#include <random>
#include <cmath>
#include <algorithm>

namespace {
unsigned Crc(const unsigned char* data, size_t n, unsigned crc = 0xFFFFFFFFu) {
    for (size_t i = 0; i < n; ++i) { crc ^= data[i]; for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1))); }
    return crc;
}
void Be32(std::vector<unsigned char>& out, unsigned v) { for (int i = 3; i >= 0; --i) out.push_back((v >> (i * 8)) & 0xFF); }
void Chunk(std::vector<unsigned char>& out, const char* type, const std::vector<unsigned char>& data) {
    Be32(out, unsigned(data.size()));
    std::vector<unsigned char> body(type, type + 4);
    body.insert(body.end(), data.begin(), data.end());
    out.insert(out.end(), body.begin(), body.end());
    Be32(out, Crc(body.data(), body.size()) ^ 0xFFFFFFFFu);
}
void SavePng(const std::string& path, int w, int h, const std::vector<unsigned char>& rgba) {
    std::vector<unsigned char> raw;
    for (int y = h - 1; y >= 0; --y) { raw.push_back(0); raw.insert(raw.end(), rgba.begin() + size_t(y) * w * 4, rgba.begin() + size_t(y + 1) * w * 4); }
    std::vector<unsigned char> z{0x78, 0x01};
    for (size_t i = 0; i < raw.size(); i += 65535) {
        const size_t n = std::min<size_t>(65535, raw.size() - i);
        z.push_back(i + n == raw.size() ? 1 : 0);
        z.push_back(n & 0xFF); z.push_back(n >> 8); z.push_back(~n & 0xFF); z.push_back((~n >> 8) & 0xFF);
        z.insert(z.end(), raw.begin() + i, raw.begin() + i + n);
    }
    unsigned a = 1, b = 0;
    for (unsigned char c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
    Be32(z, (b << 16) | a);
    std::vector<unsigned char> png{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'}, ihdr;
    Be32(ihdr, w); Be32(ihdr, h); ihdr.insert(ihdr.end(), {8, 6, 0, 0, 0});
    Chunk(png, "IHDR", ihdr); Chunk(png, "IDAT", z); Chunk(png, "IEND", {});
    if (FILE* f = std::fopen(path.c_str(), "wb")) { std::fwrite(png.data(), 1, png.size(), f); std::fclose(f); std::printf("wrote %s\n", path.c_str()); }
}
void Report(Scene& scene) {
    std::printf("-- %s  %s\n", scene.clock.Label().c_str(), scene.events.status.c_str());
    for (size_t i = 0; i < scene.npcs.size(); ++i) {
        const auto& n = *scene.npcs[i];
        const auto& v = n.GetNeeds().value;
        std::printf("%-10s %-38s hunger %.2f energy %.2f social %.2f fun %.2f  coins %3d  like %+.2f  [%s]\n",
            n.GetTraits().name.c_str(), n.CurrentJobText().c_str(), v[0], v[1], v[2], v[3], n.GetTraits().money,
            scene.dialogue.Relationship(n.GetId()), n.GetPlanNote().c_str());
    }
}
// daytest <game hours> [seed]: a day in the village with the player asking villagers for things every half
// hour (go somewhere, walk along, stop, coins, seeds, a sale), the player strolling around the plaza. Checks
// that each request is carried out, and counts every job that fails (no path, stuck) for anyone.
void DayTest(Scene& scene, float hours, unsigned seed) {
    std::mt19937 rng(seed);
    auto roll = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    struct Ask { std::string npc, what; double at; bool done = false, failed = false; std::string note; float worst = 0; };
    std::vector<Ask> asks;
    std::map<std::string, int> fails;           // "Visit failed: no path" -> count
    std::map<std::string, std::string> lastResult;
    std::map<std::string, double> errandSince;
    const double start = scene.clock.totalHours, end = start + hours;
    double nextAsk = start + .25;
    float angle = 0;
    int frames = 0;
    const char* places[] = {"tavern", "market", "plaza", "home", "field", "barn"};
    while (scene.clock.totalHours < end) {
        // The player walks slowly around the plaza.
        angle += .05f * .15f;
        scene.player.SetPosition({std::cos(angle) * 9, 0, std::sin(angle) * 9});
        scene.Update(.05f, false);
        ++frames;
        const double now = scene.clock.totalHours;
        for (auto& np : scene.npcs) {
            auto& n = *np;
            const std::string& r = n.GetLastJobResult();
            if (r != lastResult[n.GetId()]) {
                lastResult[n.GetId()] = r;
                if (r.find("failed") != std::string::npos) ++fails[r];
            }
            if (n.OnErrand()) { if (!errandSince.count(n.GetId())) errandSince[n.GetId()] = now; }
            else errandSince.erase(n.GetId());
        }
        // Check the open requests.
        for (auto& a : asks) {
            if (a.done || a.failed) continue;
            NPC* n = scene.FindNPC(a.npc);
            if (!n) { a.failed = true; a.note = "villager gone"; continue; }
            if (a.what.rfind("go_to", 0) == 0) {
                const Job* doing = n->CurrentActivity();
                if (doing && doing->label.find("agreed in conversation") != std::string::npos) { a.done = true; a.note = "arrived after " + std::to_string(int((now - a.at) * 60)) + " min"; }
                else if (n->GetLastJobResult().find("failed") != std::string::npos && !n->OnErrand()) { a.failed = true; a.note = n->GetLastJobResult(); }
                else if (now - a.at > 2.5) { a.failed = true; a.note = "not there after 2.5 h: " + n->CurrentJobText(); }
            } else if (a.what == "follow") {
                const float d = glm::length(glm::vec2(n->GetPosition().x - scene.player.GetPosition().x, n->GetPosition().z - scene.player.GetPosition().z));
                if (now - a.at > .1) a.worst = std::max(a.worst, d);
                if (scene.followerId != a.npc) { a.done = a.worst < 12; a.failed = !a.done; a.note = "followed for " + std::to_string(int((now - a.at) * 60)) + " min, farthest " + std::to_string(int(a.worst)) + " m"; }
            }
        }
        if (now < nextAsk) continue;
        nextAsk = now + .5;
        std::vector<NPC*> awake;
        for (auto& n : scene.npcs) if (!n->IsHidden() && !n->GetTraits().IsMerchant()) awake.push_back(n.get());
        if (awake.empty()) continue;
        NPC& n = *awake[size_t(roll(0, int(awake.size()) - 1))];
        ai::NpcAction act;
        std::string said, what;
        switch (roll(0, 5)) {
        case 0: case 1: { const char* p = places[roll(0, 5)]; act.action = "go_to"; act.target = p; said = std::string("go to the ") + p; what = "go_to " + std::string(p); break; }
        case 2: // only someone close enough to talk to
            if (glm::length(glm::vec2(n.GetPosition().x - scene.player.GetPosition().x, n.GetPosition().z - scene.player.GetPosition().z)) > 15) continue;
            act.action = "follow_player"; said = "come with me"; what = "follow"; break;
        case 3: act.action = "give"; act.target = roll(0, 1) ? "coins" : "seeds"; act.amount = roll(1, 3); said = "give me some " + act.target; what = "give " + act.target; break;
        case 4: act.action = "sell"; act.target = "seeds"; act.amount = 2; said = "sell me 2 seeds"; what = "sell seeds"; break;
        default:
            if (!scene.followerId.empty()) { NPC* f = scene.FindNPC(scene.followerId); if (f) { scene.dialogue.requestedActions.push_back({f->GetId(), {"stop", "", 0}, "", "stop following me"}); std::printf("%s  %s: stop\n", scene.clock.Label().c_str(), f->GetTraits().name.c_str()); } }
            continue;
        }
        ai::CheckAction(said, act);
        if ((n.GetTraits().IsKeeper()) && (what == "go_to field" || what == "go_to barn")) continue;
        scene.dialogue.requestedActions.push_back({n.GetId(), act, "", said});
        if (what == "sell seeds") scene.dialogue.requestedActions.push_back({n.GetId(), {"say_only", "", 0}, "", "yes deal"});
        asks.push_back({n.GetId(), what, now});
        std::printf("%s  %s: %s\n", scene.clock.Label().c_str(), n.GetTraits().name.c_str(), what.c_str());
    }
    std::printf("\n==== day test: %.1f game hours, %d frames\n", hours, frames);
    int ok = 0, bad = 0;
    for (const auto& a : asks) {
        const NPC* n = scene.FindNPC(a.npc);
        const char* state = a.failed ? "FAIL" : a.done ? "ok  " : "open";
        if (a.what.rfind("go_to", 0) == 0 || a.what == "follow") { a.failed ? ++bad : ++ok; std::printf("%s %-6s %-14s %s\n", state, n ? n->GetTraits().name.c_str() : "?", a.what.c_str(), a.note.c_str()); }
    }
    std::printf("requests: %d carried out, %d failed\n", ok, bad);
    for (const auto& [id, since] : errandSince) if (scene.clock.totalHours - since > 3) { NPC* n = scene.FindNPC(id); std::printf("STUCK errand: %s (%s) for %.1f h: %s / %s\n", id.c_str(), n ? n->GetTraits().name.c_str() : "?", scene.clock.totalHours - since, n ? n->errand.c_str() : "", n ? n->CurrentJobText().c_str() : ""); }
    std::printf("failed jobs (everyone, all day):\n");
    for (const auto& [why, count] : fails) std::printf("  %3d  %s\n", count, why.c_str());
    std::printf("player: coins %d seeds %d crops %d\n", scene.purse.money, scene.purse.seeds.Total(), scene.purse.crops.Total());
}
}

int main(int argc, char** argv) {
    // Debug assertions print to stderr instead of opening a dialog nobody sees.
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE); _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE); _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG);
    std::set_terminate([] { try { throw; } catch (const std::exception& e) { std::fprintf(stderr, "uncaught: %s\n", e.what()); } catch (...) {} std::abort(); });
    if (argc < 2) { std::printf("usage: village-shot <script>\n"); return 2; }
    std::ifstream script(argv[1]);
    if (!script) { std::printf("cannot open %s\n", argv[1]); return 2; }
    Window window(1280, 720, "village-shot", false);
    if (!window.GetWindow()) return 1;
    {
        // Never touch the player's own saves/village.db: start from a throwaway copy.
        std::error_code ec;
        std::filesystem::copy_file("../saves/village.db", "../saves/village-shot.db", std::filesystem::copy_options::overwrite_existing, ec);
        ai::Dialogue::databasePath = "../saves/village-shot.db";
        Scene::savePath = "../saves/village-shot-save.json"; // never the player's saved game
        Scene scene; scene.Init();
        Renderer renderer; renderer.Init();
        scene.clock.minutesPerDay = 2;
        std::string line;
        while (std::getline(script, line)) {
            std::istringstream in(line);
            std::string cmd; in >> cmd;
            if (cmd.empty() || cmd[0] == '#') continue;
            if (cmd == "hour") { float h; in >> h; scene.clock.SetHourOfDay(h); for (auto& n : scene.npcs) n->ClearJobs(); }
            else if (cmd == "speed") in >> scene.clock.minutesPerDay;
            else if (cmd == "run") {
                float seconds; in >> seconds;
                const int frames = int(seconds * 20);
                for (int f = 0; f < frames; ++f) {
                    scene.Update(.05f, false);
                    if (f % 40 == 0) { renderer.Viewport().Resize(64, 64); Camera c({0, 5, 0}, {0, 0, -1}, {0, 1, 0}); renderer.Render(scene, c, 64, 64, true); }
                }
                Report(scene);
            }
            else if (cmd == "pose") {
                // pose <npc name> <clip> <prop|-> x z yawDeg: stand still at (x, z) playing the clip with the prop in hand.
                std::string name, clip, prop; float x, z, yaw; in >> name >> std::quoted(clip) >> prop >> x >> z >> yaw;
                for (auto& n : scene.npcs) {
                    if (n->GetTraits().name != name) continue;
                    n->ClearJobs();
                    n->SetTransform({x, scene.farm.GetHeightAt(x, z), z}, glm::radians(yaw), n->GetScale());
                    Job job; job.type = JobType::UseSpot; job.label = "Pose"; job.hours = 11; job.clip = clip;
                    job.prop = prop == "-" ? "" : prop;
                    job.spot = {x, 0, z}; job.lookAt = {x + std::sin(glm::radians(yaw)), 0, z + std::cos(glm::radians(yaw))};
                    int tx = 0, tz = 0; scene.farm.GetTerrain().WorldToTile(x, z, tx, tz); job.x = tx; job.z = tz;
                    n->QueueJob(job);
                }
            }
            else if (cmd == "bone") {
                // bone <npc name> <bone>: the bone's world axes and position (scale removed)
                std::string name, bone; in >> name >> bone;
                for (auto& n : scene.npcs) {
                    glm::mat4 m;
                    if (n->GetTraits().name != name || !n->BoneTransform(bone, m)) continue;
                    std::printf("%s %s at (%.2f %.2f %.2f) x(%.2f %.2f %.2f) y(%.2f %.2f %.2f) z(%.2f %.2f %.2f) npc at (%.2f %.2f %.2f)\n", name.c_str(), bone.c_str(),
                        m[3].x, m[3].y, m[3].z, m[0].x, m[0].y, m[0].z, m[1].x, m[1].y, m[1].z, m[2].x, m[2].y, m[2].z,
                        n->GetPosition().x, n->GetPosition().y, n->GetPosition().z);
                }
            }
            else if (cmd == "crows") { std::string id; in >> id; scene.events.SendCrows(scene, id); }
            else if (cmd == "fox") scene.events.SendCrows(scene, "", true);
            else if (cmd == "thief") scene.events.SendThief(scene);
            else if (cmd == "like") { std::string id; float r; in >> id >> r; scene.dialogue.AdjustRelationship(id, r - scene.dialogue.Relationship(id)); }
            else if (cmd == "wait") { // wait <real seconds>: keep the game running in real time (model replies arrive)
                float seconds; in >> seconds;
                for (int f = 0; f < int(seconds * 20); ++f) { scene.Update(.05f, false); std::this_thread::sleep_for(std::chrono::milliseconds(50)); }
            }
            else if (cmd == "say") { // say <words>: the player's line in the open conversation
                std::string said; std::getline(in, said);
                if (!scene.dialogue.Send(scene, said)) std::printf("say: no conversation open or still replying\n");
            }
            else if (cmd == "quest") { // quest: the request in progress and the conversation so far
                const char* states[] = {"none", "walking", "asked", "accepted"};
                std::printf("quest: %s %s %d %s for %d coins | %s\n", states[scene.quest.state], scene.quest.npcId.c_str(), scene.quest.amount,
                            scene.quest.good.c_str(), scene.quest.reward, scene.QuestText().c_str());
                for (const auto& l : scene.dialogue.Lines()) std::printf("   %s %s\n", l.fromPlayer ? ">" : "<", l.text.c_str());
                std::printf("player: coins %d seeds %d crops %d\n", scene.purse.money, scene.purse.seeds.Total(), scene.purse.crops.Total());
            }
            else if (cmd == "prompt") { // prompt: every message of the open conversation, as the model gets it (minus the persona)
                const auto& h = scene.dialogue.History();
                for (size_t i = 1; i < h.size(); ++i) std::printf("--- %s\n%s\n", h[i].role.c_str(), h[i].content.c_str());
            }
            else if (cmd == "questgoods") { // questgoods [n]: the player carries n (default: all) of what the taken request asks for
                int n = scene.quest.amount; in >> n;
                (scene.quest.good == "crops" ? scene.purse.crops : scene.purse.seeds)[scene.quest.kind] = n;
            }
            else if (cmd == "remember") { // remember <npc_id> <about: player or npc_id> <words>: add a memory as the game would
                ai::Memory m; in >> m.npcId >> m.about; std::getline(in, m.text);
                m.text.erase(0, m.text.find_first_not_of(' '));
                m.gameTime = scene.clock.totalHours; m.importance = 4;
                scene.dialogue.db.AddMemory(m); scene.dialogue.db.Flush();
            }
            else if (cmd == "talk") { // talk <name>: open a conversation with a villager
                std::string name; in >> name;
                for (auto& n : scene.npcs) if (n->GetTraits().name == name) scene.dialogue.Open(scene, *n);
            }
            else if (cmd == "ask") { // ask <name>: that villager comes to ask the player for something
                std::string name; in >> name;
                for (auto& n : scene.npcs) if (n->GetTraits().name == name) scene.StartQuest(*n);
            }
            else if (cmd == "perf") { // perf <real seconds> [talk]: render 1280x720 as fast as it goes, timing update and render
                // talk: keep a conversation going with the open villager (a new line as soon as a reply is done).
                float seconds; std::string mode; in >> seconds >> mode;
                const char* lines[] = {"how is the harvest going", "tell me about the tavern", "what do you think of the weather", "who is the best farmer here", "anything new in the village"};
                const int w = 1280, h = 720;
                renderer.Viewport().Resize(w, h);
                Camera camera(scene.player.GetPosition() + glm::vec3(0, 6, 9), {0, 0, -1}, {0, 1, 0});
                camera.LookAt(scene.player.GetPosition());
                std::vector<double> frame, update, dlg, render, busyFrame;
                int said = 0;
                using clk = std::chrono::steady_clock;
                const auto start = clk::now(); auto last = start;
                while (std::chrono::duration<double>(clk::now() - start).count() < seconds) {
                    if (mode == "talk" && scene.dialogue.IsOpen()) {
                        if (NPC* n = scene.FindNPC(scene.dialogue.TalkingTo())) { const glm::vec3 p = n->GetPosition() + glm::vec3(1.2f, 0, 0); scene.player.SetPosition(p); }
                        if (!scene.dialogue.Replying()) scene.dialogue.Send(scene, lines[said++ % 5]);
                    }
                    const auto t0 = clk::now();
                    scene.Update(std::chrono::duration<float>(t0 - last).count(), false);
                    const auto t1 = clk::now();
                    renderer.Render(scene, camera, w, h, true);
                    glFinish();
                    const auto t2 = clk::now();
                    const double ms = std::chrono::duration<double, std::milli>(t2 - last).count();
                    last = t2;
                    frame.push_back(ms);
                    update.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
                    dlg.push_back(scene.dialogue.lastUpdateMs);
                    render.push_back(std::chrono::duration<double, std::milli>(t2 - t1).count());
                    if (scene.dialogue.LlmBusy()) busyFrame.push_back(ms);
                }
                auto stats = [](const char* what, std::vector<double> v) {
                    if (v.empty()) { std::printf("  %-14s -\n", what); return; }
                    double sum = 0; for (double x : v) sum += x;
                    std::sort(v.begin(), v.end());
                    std::printf("  %-14s avg %6.2f ms  p95 %6.2f  max %6.2f  (%zu frames)\n", what, sum / v.size(), v[v.size() * 95 / 100], v.back(), v.size());
                };
                std::printf("GPU: %s | model: %s\n", (const char*)glGetString(GL_RENDERER), scene.dialogue.ModelStatus().c_str());
                if (mode == "talk") for (const auto& l : scene.dialogue.Lines()) std::printf("   %s %s\n", l.fromPlayer ? ">" : "<", l.text.c_str());
                std::printf("perf %s: %.0f fps over %.0f s, %d player lines\n", mode.c_str(), frame.size() / seconds, seconds, said);
                stats("frame", frame); stats("update", update); stats("  dialogue", dlg); stats("render+gpu", render); stats("frame (model busy)", busyFrame);
            }
            else if (cmd == "loadworld") { // loadworld [path]: load an editor world file, as the game does at start
                std::string path; in >> path;
                const auto result = scene.LoadWorld(path.empty() ? Scene::worldPath : std::filesystem::path(path));
                std::printf("loadworld: %s\n", result ? "ok" : result.error.c_str());
            }
            else if (cmd == "savegame" || cmd == "loadgame") {
                std::string note;
                const bool ok = cmd == "savegame" ? scene.SaveGame(note) : scene.LoadGame(note);
                std::printf("%s: %s (%s)\n", cmd.c_str(), ok ? "ok" : "FAILED", note.c_str());
            }
            else if (cmd == "state") { // state: clock, purse, farm soil and every villager, one line each
                std::map<int, int> soil; int stages = 0;
                const auto& t = scene.farm.GetTerrain();
                for (int z = 0; z < t.GetNumTiles(); ++z) for (int x = 0; x < t.GetNumTiles(); ++x) {
                    const Tile* tile = t.GetTile(x, z);
                    if (tile && tile->IsFarm()) { ++soil[int(tile->type)]; stages += tile->crop.growthStage; }
                }
                std::printf("state %s | player (%.1f, %.1f) coins %d seeds %d crops %d | soil", scene.clock.Label().c_str(),
                    scene.player.GetPosition().x, scene.player.GetPosition().z, scene.purse.money, scene.purse.seeds.Total(), scene.purse.crops.Total());
                for (const auto& [type, n] : soil) std::printf(" t%d:%d", type, n);
                std::printf(" stages %d | quest %d %s\n", stages, int(scene.quest.state), scene.quest.npcId.c_str());
                for (auto& n : scene.npcs) std::printf("   %-6s (%.1f, %.1f) coins %d seeds %d crops %d barn %d hunger %.2f liking %.2f\n",
                    n->GetTraits().name.c_str(), n->GetPosition().x, n->GetPosition().z, n->GetTraits().money, n->GetTraits().seeds,
                    n->GetTraits().numCrops, n->GetStoredCrops(), n->GetNeeds().value[NeedHunger], scene.dialogue.Relationship(n->GetId()));
            }
            else if (cmd == "trade") { // trade <deal>: open the merchant's panel and take a deal (1 = first row)
                int deal = 1; in >> deal;
                scene.tradeOpen = true;
                for (const auto& d : scene.TradeDeals()) std::printf("   deal: %s (%+d)%s\n", d.label.c_str(), d.coins, d.possible ? "" : " (can't)");
                scene.Trade(deal - 1);
                scene.tradeOpen = false;
                std::printf("trade: %s | seed in hand %s | %s\n", scene.interactionMessage.c_str(), scene.SeedLine().c_str(), scene.CropLine().c_str());
            }
            else if (cmd == "fields") { // fields: planted tiles per crop type and stage
                std::map<std::string, int> count;
                const auto& t = scene.farm.GetTerrain();
                for (int z = 0; z < t.GetNumTiles(); ++z) for (int x = 0; x < t.GetNumTiles(); ++x) {
                    const Tile* tile = t.GetTile(x, z);
                    if (!tile || tile->type < TileType::Seeded || tile->type > TileType::Withered) continue;
                    ++count[std::string(CropName(scene.farm.CropTypeAt(x, z))) + " type" + std::to_string(int(tile->type)) + " stage" + std::to_string(tile->crop.growthStage) + " every" + std::to_string(int(tile->crop.growthTime)) + "h"];
                }
                for (const auto& [k, n] : count) std::printf("   field %-34s %d\n", k.c_str(), n);
            }
            else if (cmd == "daytest") { float h = 24; unsigned seed = 1; in >> h >> seed; DayTest(scene, h, seed); }
            else if (cmd == "purse") { int seeds = 0, crops = 0; in >> scene.purse.money >> seeds >> crops; scene.purse.seeds = {}; scene.purse.crops = {}; scene.purse.seeds[CropCorn] = seeds; scene.purse.crops[CropCorn] = crops; }
            else if (cmd == "agree") { // agree <name> <action> <target> <amount> [player's words]: a reply to the player
                std::string name, said; ai::NpcAction a; in >> name >> a.action >> a.target >> a.amount;
                std::getline(in, said);
                if (a.target == "-") a.target.clear();
                ai::CheckAction(said, a);
                for (auto& n : scene.npcs) if (n->GetTraits().name == name) scene.dialogue.requestedActions.push_back({n->GetId(), a, "", said});
            }
            else if (cmd == "where") { // where: each villager's job, errand and coins
                for (auto& n : scene.npcs) std::printf("%s: %s | errand '%s' | coins %d seeds %d\n", n->GetTraits().name.c_str(),
                    n->CurrentJobText().c_str(), n->errand.c_str(), n->GetTraits().money, n->GetTraits().seeds);
                std::printf("player: coins %d seeds %d crops %d\n", scene.purse.money, scene.purse.seeds.Total(), scene.purse.crops.Total());
            }
            else if (cmd == "player") { float x, z; in >> x >> z; scene.player.SetPosition({x, scene.farm.GetHeightAt(x, z), z}); }
            else if (cmd == "shot") {
                std::string out; glm::vec3 eye, at; in >> out >> eye.x >> eye.y >> eye.z >> at.x >> at.y >> at.z;
                const int w = 1280, h = 720;
                Camera camera(eye, {0, 0, -1}, {0, 1, 0});
                camera.LookAt(at);
                renderer.Viewport().Resize(w, h);
                renderer.Render(scene, camera, w, h, true);
                renderer.Viewport().Bind();
                std::vector<unsigned char> pixels(size_t(w) * h * 4);
                glPixelStorei(GL_PACK_ALIGNMENT, 1);
                glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
                for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                SavePng(out, w, h, pixels);
            } else if (cmd == "spots") {
                for (const auto& s : scene.spots) std::printf("spot %-10s (%.1f, %.1f) %s\n", s.kind.c_str(), s.position.x, s.position.z, s.owner.c_str());
            } else std::printf("unknown command: %s\n", cmd.c_str());
            std::fflush(stdout);
        }
        scene.dialogue.Shutdown();
    }
    glfwTerminate();
    return 0;
}
