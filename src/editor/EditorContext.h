#pragma once
#include "scene/Scene.h"
#include "Renderer.h"
#include "Vendor/imgui/imgui.h"
#include <functional>

enum class TransformTool { Select, Move, Rotate, Scale };
struct EditorState {
    bool enabled = true, running = false, step = false, resetLayout = false;
    bool viewportHovered = false, viewportFocused = false, viewportVisible = false;
    bool captureMouse = false, focusSelection = false, snap = false;
    float moveSpeed = 12, sensitivity = 0.7f, snapDistance = .5f;
    SceneObject selection = SceneObject::NPC;
    TransformTool tool = TransformTool::Move;
    ImVec2 viewportOrigin{}, viewportSize{};
    Camera camera{{8, 5, 12}, {0, 0, -1}, {0, 1, 0}};
};
struct EditorContext;
struct EditorObject {
    SceneObject id;
    const char* name;
    std::function<void(EditorContext&)> inspector;
};
struct EditorContext {
    Scene& scene;
    Renderer& renderer;
    EditorState& state;
    std::vector<EditorObject>& objects;
};

class EditorPanel {
public:
    explicit EditorPanel(const char* title) : title(title) {}
    virtual ~EditorPanel() = default;
    const char* Title() const { return title; }
    virtual void Draw(EditorContext& context) = 0;
    bool visible = true;
private:
    const char* title;
};
