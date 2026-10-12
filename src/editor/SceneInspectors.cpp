#include "Panels.h"
#include "EditorWidgets.h"
#include <algorithm>
using namespace EditorWidgets;

static void DrawNPC(EditorContext& c) {
    auto& npc = c.scene.npc;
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
        bool model = npc.IsUsingModel();
        if (ImGui::Checkbox("Render imported model", &model)) npc.SetUseModel(model);
        ImGui::Text("Bones: %d", npc.GetModel() ? npc.GetModel()->GetBoneCount() : 0);
    }
    if (Section("Behavior")) {
        const char* states[] = {"Idle", "Walking", "Running", "Using tool", "Jumping"};
        ImGui::Text("State: %s", states[static_cast<int>(npc.GetCurrentState())]);
        Vector3("Target", c.scene.npcTarget);
        ImGui::SliderFloat("Speed", &c.scene.npcSpeed, .1f, 15);
        static int tx = 14, tz = 14;
        auto& terrain = c.scene.farm.GetTerrain();
        ImGui::SliderInt("Tile X", &tx, 0, terrain.GetNumTiles() - 1);
        ImGui::SliderInt("Tile Z", &tz, 0, terrain.GetNumTiles() - 1);
        if (ImGui::Button("Target this tile")) {
            c.scene.npcTarget = {-terrain.GetHalfSize() + (tx + .5f) * terrain.GetTileSize(),
                npc.GetGroundOffset(), -terrain.GetHalfSize() + (tz + .5f) * terrain.GetTileSize()};
        }
        if (ImGui::Button("Move")) c.scene.SetNPCAction(NPCAction::Wander);
        ImGui::SameLine(); if (ImGui::Button("Plant")) c.scene.SetNPCAction(NPCAction::Plant);
        ImGui::SameLine(); if (ImGui::Button("Water")) c.scene.SetNPCAction(NPCAction::Water);
        if (ImGui::Button("Harvest")) c.scene.SetNPCAction(NPCAction::Harvest);
        ImGui::SameLine(); if (ImGui::Button("Stop / Idle")) c.scene.SetNPCAction(NPCAction::None);
        if (!c.state.running) ImGui::TextWrapped("Simulation paused. Resume or Step to run behavior.");
    }
    if (Section("Physics")) {
        const auto& p = npc.GetPhysics();
        ImGui::Text("Velocity: %.2f, %.2f, %.2f", p.velocity.x, p.velocity.y, p.velocity.z);
        ImGui::Text("Grounded: %s", p.isGrounded ? "Yes" : "No");
    }
}
void RegisterSceneInspectors(std::vector<EditorObject>& objects) {
    objects.push_back({SceneObject::World, "World", [](EditorContext& c) {
        ImGui::Text("Simulation time: %.1f s", c.scene.time);
        ImGui::TextWrapped("Select a child to inspect it. Changes apply to this session.");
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
            Vector3("Sun direction", c.scene.sunDirection, .01f);
            ImGui::ColorEdit3("Sun color", &c.scene.sunColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
            ImGui::ColorEdit3("Ambient", &c.scene.ambientColor.x);
        }
    }});
    objects.push_back({SceneObject::Terrain, "Terrain", [](EditorContext& c) {
        auto& t = c.scene.farm.GetTerrain();
        ImGui::Text("Grid: %d x %d", t.GetNumTiles(), t.GetNumTiles());
        ImGui::Text("Tile size: %.1f m", t.GetTileSize());
        ImGui::Text("World size: %.1f m", t.GetWorldSize());
    }});
    objects.push_back({SceneObject::Farm, "Farm", [](EditorContext& c) {
        const auto p = c.scene.player.GetPosition();
        ImGui::Text("Player on plot: %s", c.scene.farm.IsOnFarmPlot(p.x, p.z) ? "Yes" : "No");
        ImGui::TextWrapped("%s", c.scene.farm.GetTileStatusText(p.x, p.z).c_str());
        ImGui::TextWrapped("In first person, stand on a plot and press E to plant, water or harvest.");
    }});
    objects.push_back({SceneObject::NPC, "NPC_01", DrawNPC});
    objects.push_back({SceneObject::Player, "Player", [](EditorContext& c) {
        auto position = c.scene.player.GetPosition();
        if (Vector3("Feet position", position)) c.scene.player.SetPosition(position);
        const auto velocity = c.scene.player.GetVelocity();
        ImGui::Text("Velocity: %.2f, %.2f, %.2f", velocity.x, velocity.y, velocity.z);
        ImGui::Text("Grounded: %s", c.scene.player.IsGrounded() ? "Yes" : "No");
        ImGui::TextWrapped("First-person controller. F1 / Play enters gameplay.");
    }});
}
