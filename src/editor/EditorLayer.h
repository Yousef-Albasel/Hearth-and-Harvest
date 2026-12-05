#pragma once
#include "EditorContext.h"
#include <memory>

class EditorLayer {
public:
    EditorLayer();
    void Draw(Scene& scene, Renderer& renderer);
    void ProcessInput(GLFWwindow* window, float dt);
    void AddPanel(std::unique_ptr<EditorPanel> panel) { panels.push_back(std::move(panel)); }
    void RegisterObject(EditorObject object) { objects.push_back(std::move(object)); }
    EditorState& State() { return state; }
    static void ApplyTheme();
private:
    EditorState state;
    std::vector<EditorObject> objects;
    std::vector<std::unique_ptr<EditorPanel>> panels;
    bool wasCaptured = false;
    double lastX = 0, lastY = 0;
    char worldPath[512] = "../saves/world.json";
    std::string persistenceStatus;
    void DrawMenu(Scene& scene);
    void BuildLayout(ImGuiID dockspace, ImVec2 size);
    void Focus(Scene& scene);
};
