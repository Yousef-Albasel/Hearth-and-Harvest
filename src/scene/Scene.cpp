#include "Scene.h"
#include <algorithm>

void Scene::Init() {
    farm.Init(32, 2);
    sky.Init();
    npc.Init();
    npc.SetTransform({0, npc.GetGroundOffset(), 0}, 0, 1);
    player.SetPosition({0, farm.GetHeightAt(0, 6), 6});
    player.Update(0, farm.GetHeightAt(0, 6));
    Log("Scene ready. F1 switches between editor and first person.");
}
void Scene::Update(float dt, bool updatePlayer) {
    dt = std::clamp(dt, 0.0f, 0.1f);
    time += dt;
    sky.Update(dt);
    farm.Update(dt);
    messageTimer = std::max(0.0f, messageTimer - dt);
    if (messageTimer == 0) interactionMessage.clear();
    if (updatePlayer) {
        auto p = player.GetPosition();
        player.Update(dt, farm.GetHeightAt(p.x, p.z));
    }
    switch (npcAction) {
    case NPCAction::Wander: npc.Wander(npcTarget, npcSpeed, dt); break;
    case NPCAction::Plant: npc.Plant(&farm, npcTarget, npcSpeed, dt); break;
    case NPCAction::Water: npc.Water(&farm, npcTarget, npcSpeed, dt); break;
    case NPCAction::Harvest: npc.Harvest(&farm, npcTarget, npcSpeed, dt); break;
    default: break;
    }
    npc.Update(dt);
    npc.ResolveGround(farm);
}
void Scene::SetNPCAction(NPCAction action) {
    npcAction = action;
    npc.Idle();
    const char* names[] = {"Stopped", "Move to target", "Plant", "Water", "Harvest"};
    Log(std::string("NPC: ") + names[static_cast<int>(action)]);
}
void Scene::LoadNPCModel(ModelType type) {
    npc.LoadModel(type);
    Log(std::string(npc.GetModel() ? "Loaded model: " : "Model unavailable: ") + GetModelTypeName(type));
}
void Scene::PreviewAnimation(const std::string& clip) {
    npcAction = NPCAction::None;
    npc.StartPreview(clip);
    Log("Animation preview: " + clip);
}
void Scene::ReloadAnimations() {
    if (auto* model = npc.GetModel()) {
        model->ReloadAnimations();
        if (!model->HasAnimation(npc.GetPreviewClip())) npc.StopPreview();
        npc.SetPreviewTime(0);
        Log("Animation files reloaded.");
    }
}
void Scene::Interact() {
    auto p = player.GetPosition();
    const auto result = farm.Interact(p.x, p.z);
    if (!result.message.empty()) {
        interactionMessage = result.message;
        messageTimer = 2.5f;
        Log(result.message);
    }
}
void Scene::Log(const std::string& message) {
    if (messages.size() >= 200) messages.pop_front();
    messages.push_back(message);
}
