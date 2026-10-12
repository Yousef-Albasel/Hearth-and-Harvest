#pragma once
#include "environment/Farm.h"
#include "environment/Sky.h"
#include "NPC/NPC.h"
#include "player/FirstPersonController.h"
#include <deque>

enum class SceneObject { None, World, Sky, Terrain, Farm, NPC, Player };
enum class NPCAction { None, Wander, Plant, Water, Harvest };

// Game state and commands. No ImGui or editor dependency.
class Scene {
public:
    void Init();
    void Update(float dt, bool updatePlayer);
    void UpdatePreview(float dt) { npc.AdvancePreview(dt); }
    void SetNPCAction(NPCAction action);
    void LoadNPCModel(ModelType type);
    void PreviewAnimation(const std::string& clip);
    void ReloadAnimations();
    void Interact();
    void Log(const std::string& message);
    Farm farm;
    Sky sky;
    NPC npc;
    FirstPersonController player;
    glm::vec3 sunDirection{0.5f, 0.8f, -0.5f};
    glm::vec3 sunColor{1.1f, 0.95f, 0.8f}, ambientColor{0.35f, 0.4f, 0.55f};
    glm::vec3 npcTarget{0, 1.25f, 0};
    float npcSpeed = 3.0f;
    NPCAction npcAction = NPCAction::None;
    float time = 0, messageTimer = 0;
    std::string interactionMessage;
    std::deque<std::string> messages;
};
