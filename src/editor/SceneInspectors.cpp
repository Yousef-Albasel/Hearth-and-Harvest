#include "Panels.h"
#include "EditorWidgets.h"
#include "MapTools.h"
#include <algorithm>
using namespace EditorWidgets;

static void DrawNPC(EditorContext& c) {
    if (ImGui::BeginCombo("Villager", c.scene.ActiveNPC().GetTraits().name.c_str())) {
        for (int i = 0; i < int(c.scene.npcs.size()); ++i) {
            ImGui::PushID(i);
            if (ImGui::Selectable(c.scene.npcs[i]->GetTraits().name.c_str(), i == c.scene.selectedNPC)) c.scene.selectedNPC = i;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    auto& npc = c.scene.ActiveNPC();
    if (Section("Persona")) {
        const auto& traits = npc.GetTraits();
        ImGui::Text("%s  (%s)",traits.name.c_str(),npc.GetId().c_str());
        ImGui::TextWrapped("%s",traits.persona.c_str());
        ImGui::Text("Money: %d coins   Seeds: %d",traits.money,traits.seeds);
        ImGui::Text("Crops: %d carried, %d in the barn",traits.numCrops,npc.GetStoredCrops());
        if(traits.IsKeeper()) ImGui::Text("Role: tavern keeper (no farm)");
        else if(traits.IsMerchant()) ImGui::Text("Role: merchant at the market stalls (no farm)");
        else {
            ImGui::Text("Farm: tiles (%d, %d), %d x %d",traits.farm.x,traits.farm.z,traits.farm.width,traits.farm.height);
            const char* choices[]={"plaza","tavern","home"};
            const int index=int(std::find_if(c.scene.npcs.begin(),c.scene.npcs.end(),[&](const auto& n) { return n.get()==&npc; })-c.scene.npcs.begin());
            ImGui::Text("Evening: likes the %s; tonight the %s",traits.leisure.c_str(),
                choices[int(EveningChoice(traits,c.scene.clock.Day(),unsigned(index)))]);
        }
    }
    if (Section("Transform")) {
        auto position = npc.GetPosition();
        float yaw = glm::degrees(npc.GetRotation()), scale = npc.GetScale();
        bool changed = Vector3("Position", position);
        changed |= ImGui::DragFloat("Yaw", &yaw, .5f, 0, 0, "%.1f deg");
        changed |= ImGui::DragFloat("Scale", &scale, .01f, .1f, 5, "%.2f");
        if (changed) npc.SetTransform(position, glm::radians(yaw), scale);
        if (ImGui::Button("Place on ground")) {
            position.y = c.scene.farm.GetHeightAt(position.x, position.z) + npc.GetGroundOffset();
            npc.SetTransform(position, npc.GetRotation(), npc.GetScale());
        }
    }
    if (Section("Model")) {
        int type = static_cast<int>(npc.GetModelType());
        const char* names[static_cast<int>(ModelType::COUNT)];
        for (int i = 0; i < static_cast<int>(ModelType::COUNT); ++i) names[i] = GetModelTypeName(static_cast<ModelType>(i));
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Combo("##model", &type, names, static_cast<int>(ModelType::COUNT))) c.scene.LoadNPCModel(static_cast<ModelType>(type));
        ImGui::Text("Bones: %d", npc.GetModel() ? npc.GetModel()->GetBoneCount() : 0);
    }
    if (Section("Jobs")) {
        const char* states[] = {"Idle", "Walking", "Running", "Using tool", "Jumping", "Sitting"};
        ImGui::Text("Now: %s", npc.CurrentJobText().c_str());
        ImGui::Text("State: %s   Stored at barn: %d", states[static_cast<int>(npc.GetCurrentState())], npc.GetStoredCrops());
        float speed = npc.GetMoveSpeed();
        if (ImGui::SliderFloat("Speed", &speed, .1f, 15)) npc.SetMoveSpeed(speed);
        if (npc.GetJobs().empty()) ImGui::TextDisabled("No queued jobs");
        for (const auto& job : npc.GetJobs()) {
            if (IsActivity(job.type) && job.endHour >= 0) ImGui::BulletText("%s until %02d:00 at tile (%d, %d)", JobName(job.type), int(job.endHour), job.x, job.z);
            else if (IsActivity(job.type)) ImGui::BulletText("%s (%.1f h) at tile (%d, %d)", JobName(job.type), job.hours, job.x, job.z);
            else ImGui::BulletText("%s tile (%d, %d)", JobName(job.type), job.x, job.z);
        }
        if (!npc.GetLastJobResult().empty()) ImGui::TextWrapped("Last: %s", npc.GetLastJobResult().c_str());
        if (ImGui::Button("Clear jobs")) npc.ClearJobs();
        if (!c.state.running) ImGui::TextWrapped("Simulation paused. Resume or Step to run jobs.");
    }
    if (Section("Needs and plan")) {
        const auto& needs = npc.GetNeeds();
        for (int n = 0; n < NeedCount; ++n) {
            ImGui::ProgressBar(needs.value[n], ImVec2(120, 0), "");
            ImGui::SameLine(); ImGui::Text("%s %.2f", NeedName(NeedIndex(n)), needs.value[n]);
        }
        ImGui::Text("Likes the player: %+.2f", c.scene.events.Liking(c.scene, npc.GetId()));
        const auto& goal = npc.GetDailyGoal();
        if (!goal.option.empty()) ImGui::TextWrapped("Goal today: %s (+%.1f) %s", goal.option.c_str(), goal.bonus, goal.why.c_str());
        if (!npc.GetPlanNote().empty()) ImGui::TextWrapped("Last plan: %s", npc.GetPlanNote().c_str());
        if (npc.GetTraits().IsFarmer() && ImGui::TreeNode("Options right now")) {
            const size_t index = size_t(c.scene.selectedNPC);
            for (const auto& option : c.scene.PlanOptions(index)) ImGui::BulletText("%.2f  %s", option.score, option.label.c_str());
            ImGui::TreePop();
        }
    }
    if (Section("Physics")) {
        const auto& p = npc.GetPhysics();
        ImGui::Text("Velocity: %.2f, %.2f, %.2f", p.velocity.x, p.velocity.y, p.velocity.z);
        ImGui::Text("Grounded: %s", p.isGrounded ? "Yes" : "No");
    }
}
void RegisterSceneInspectors(std::vector<EditorObject>& objects) {
    objects.push_back({SceneObject::Map, "Map labels & navigation", DrawMapInspector});
    objects.push_back({SceneObject::World, "World", [](EditorContext& c) {
        ImGui::Text("Simulation time: %.1f s", c.scene.time);
        if (Section("Game clock")) {
            auto& clock = c.scene.clock;
            ImGui::Text("%s", clock.Label().c_str());
            ImGui::SliderFloat("Real minutes per day", &clock.minutesPerDay, 1, 120);
            ImGui::Checkbox("Pause clock", &clock.paused);
            float hour = clock.HourOfDay();
            if (ImGui::SliderFloat("Hour of day", &hour, 0, 23.99f, "%.2f")) clock.SetHourOfDay(hour);
        }
        if (Section("Market and tavern")) {
            const auto& e = c.scene.economy;
            ImGui::Text("Seeds %d coins, crops sell for %d, a drink costs %d", e.seedPrice, e.cropPrice, e.drinkPrice);
            ImGui::Text("Market open %02d:00-%02d:00, tavern %02d:00-%02d:00", int(e.marketOpen), int(e.marketClose), int(e.tavernOpen), int(e.tavernClose));
            ImGui::Text("Farmers sell at %d crops, or any after %02d:00", e.sellWhenHolding, int(e.sellAfterHour));
            int taken = 0;
            for (const auto& owner : c.scene.seatOwners) taken += !owner.empty();
            ImGui::Text("Tavern seats: %d of %d taken", taken, int(c.scene.seatOwners.size()));
            ImGui::Text("Player: %d coins, %d seeds, %d crops", c.scene.purse.money, c.scene.purse.seeds.Total(), c.scene.purse.crops.Total());
            ImGui::TextDisabled("Prices: assets/world/market.json (read at start).");
        }
        if (Section("Village life")) {
            auto& scene = c.scene;
            ImGui::TextWrapped("%s", scene.events.status.empty() ? "Quiet: no raiders, no thief." : scene.events.status.c_str());
            if (ImGui::Button("Send crows")) scene.events.SendCrows(scene);
            ImGui::SameLine();
            if (ImGui::Button("Send a fox")) scene.events.SendCrows(scene, "", true);
            ImGui::SameLine();
            if (ImGui::Button("Send the thief")) scene.events.SendThief(scene);
            ImGui::SeparatorText("Activity spots");
            static int kindPick = 0;
            std::vector<const char*> kinds;
            for (const auto& [id, kind] : scene.activities.kinds) kinds.push_back(id.c_str());
            if (!kinds.empty()) {
                kindPick = std::clamp(kindPick, 0, int(kinds.size()) - 1);
                ImGui::Combo("Kind", &kindPick, kinds.data(), int(kinds.size()));
                if (ImGui::Button("Add where the player stands")) {
                    const auto p = scene.player.GetPosition();
                    scene.AddSpot(kinds[kindPick], {p.x, scene.farm.GetHeightAt(p.x, p.z), p.z}, 0);
                }
            }
            std::string removeId;
            for (auto& spot : scene.spots) {
                ImGui::PushID(spot.id.c_str());
                const std::string label = spot.kind + (spot.fromProp ? "  (from prop)" : "") + (spot.owner.empty() ? "" : "  - " + spot.owner);
                if (spot.fromProp) ImGui::BulletText("%s at %.1f, %.1f", label.c_str(), spot.position.x, spot.position.z);
                else if (ImGui::TreeNode(label.c_str())) {
                    glm::vec3 position = spot.position;
                    float yaw = glm::degrees(spot.yaw);
                    bool changed = Vector3("Position", position);
                    changed |= ImGui::DragFloat("Facing", &yaw, 1, 0, 0, "%.0f deg");
                    if (changed) scene.UpdateSpot(spot.id, spot.kind, position, glm::radians(yaw));
                    if (ImGui::Button("Remove")) removeId = spot.id;
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
            if (!removeId.empty()) scene.RemoveSpot(removeId);
            ImGui::TextDisabled("Props add spots through \"spots\" in village.json; added spots save with the world.");
        }
        if (Section("Shadows and atmosphere")) {
            auto& g = c.scene.graphics;
            ImGui::Checkbox("Sun shadows", &g.shadows);
            const int sizes[] = {1024, 2048, 4096};
            int pick = g.shadowResolution >= 4096 ? 2 : g.shadowResolution >= 2048 ? 1 : 0;
            if (ImGui::Combo("Shadow resolution", &pick, "1024\0" "2048\0" "4096\0")) g.shadowResolution = sizes[pick];
            ImGui::SliderFloat("Shadow distance", &g.shadowDistance, 30, 250, "%.0f m");
            ImGui::SliderFloat("Fog density", &g.fogDensity, 0, .03f, "%.4f");
            ImGui::TextDisabled("Shadows switch off while the sun is below the horizon.");
        }
        if (Section("Night lights")) {
            auto& g = c.scene.graphics;
            ImGui::Checkbox("Lanterns light up at night", &g.lanterns);
            ImGui::SliderFloat("Lantern intensity", &g.lanternIntensity, 0, 3, "%.2f");
            ImGui::Text("Night: %.0f%% (fades on 17:45-19:15, off 05:30-06:45)", c.scene.NightLights() * 100);
            ImGui::TextDisabled("Lights come from models with \"light\" in village.json; the 16 nearest are used.");
        }
        ImGui::TextWrapped("Select a child to inspect it. Scene > Save World preserves world changes.");
        if (Section("Editor camera")) {
            auto position = c.state.camera.getCameraPos();
            if (Vector3("Position", position)) c.state.camera.setCameraPos(position);
            ImGui::SliderFloat("Move speed", &c.state.moveSpeed, 1, 60);
            ImGui::SliderFloat("Sensitivity", &c.state.sensitivity, .1f, 2);
        }
        if (Section("Diagnostics")) {
            ImGui::Text("%.1f FPS | %.2f ms", ImGui::GetIO().Framerate, 1000 / std::max(1.f, ImGui::GetIO().Framerate));
            ImGui::TextWrapped("OpenGL: %s", glGetString(GL_VERSION));
            ImGui::TextWrapped("GPU: %s", glGetString(GL_RENDERER));
        }
    }});
    objects.push_back({SceneObject::Sky, "Sky", [](EditorContext& c) {
        if (Section("Lighting")) {
            if (!c.scene.clock.paused) {
                // The running clock moves the sun; edit the full-daylight colors instead.
                ImGui::TextWrapped("The game clock drives the sun. Pause it in World to set the sun by hand.");
                ImGui::ColorEdit3("Daylight sun color", &c.scene.daySunColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
                ImGui::ColorEdit3("Daylight ambient", &c.scene.dayAmbientColor.x);
            } else {
                Vector3("Sun direction", c.scene.sunDirection, .01f);
                ImGui::ColorEdit3("Sun color", &c.scene.sunColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
                ImGui::ColorEdit3("Ambient", &c.scene.ambientColor.x);
            }
        }
    }});
    objects.push_back({SceneObject::Terrain, "Terrain", [](EditorContext& c) {
        auto& t = c.scene.farm.GetTerrain();
        ImGui::Text("Grid: %d x %d", t.GetNumTiles(), t.GetNumTiles());
        ImGui::Text("Tile size: %.1f m", t.GetTileSize());
        ImGui::Text("World size: %.1f m", t.GetWorldSize());
    }});
    objects.push_back({SceneObject::Farm, "Farm", [](EditorContext& c) {
        if(Section("Paint farmland")) {
            bool editing=c.state.tileBrush!=TileBrush::Off;
            if(ImGui::Checkbox("Edit with mouse",&editing)) c.state.tileBrush=editing ? TileBrush::Add : TileBrush::Off;
            if(ImGui::RadioButton("Add farmland",c.state.tileBrush==TileBrush::Add)) c.state.tileBrush=TileBrush::Add;
            ImGui::SameLine();
            if(ImGui::RadioButton("Erase",c.state.tileBrush==TileBrush::Erase)) c.state.tileBrush=TileBrush::Erase;
            ImGui::TextWrapped("Click or drag on the ground in Scene View. Green adds soil; red erases soil and crops. Shift temporarily erases.");
            ImGui::TextWrapped("Save using Scene > Save World. Load restores painted tiles and crop progress.");
            ImGui::Separator();
        }
        const auto p = c.scene.player.GetPosition();
        ImGui::Text("Player on plot: %s", c.scene.farm.IsOnFarmPlot(p.x, p.z) ? "Yes" : "No");
        ImGui::TextWrapped("%s", c.scene.farm.GetTileStatusText(p.x, p.z).c_str());
        ImGui::TextWrapped("In first person, stand on a plot and press E to plant, water or harvest.");
    }});
    objects.push_back({SceneObject::NPC, "Villager", DrawNPC});
    objects.push_back({SceneObject::Props, "Props (buildings)", DrawPropsInspector});
    objects.push_back({SceneObject::Player, "Player", [](EditorContext& c) {
        auto position = c.scene.player.GetPosition();
        if (Vector3("Feet position", position)) c.scene.player.SetPosition(position);
        const auto velocity = c.scene.player.GetVelocity();
        ImGui::Text("Velocity: %.2f, %.2f, %.2f", velocity.x, velocity.y, velocity.z);
        ImGui::Text("Grounded: %s", c.scene.player.IsGrounded() ? "Yes" : "No");
        ImGui::TextWrapped("First-person controller. F1 / Play enters gameplay.");
    }});
}
