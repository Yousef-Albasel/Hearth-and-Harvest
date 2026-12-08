#pragma once
#include "scene/Scene.h"
#include "Renderer.h"
#include "Vendor/imgui/imgui.h"
#include <functional>

enum class TransformTool { Select, Move, Rotate, Scale };
enum class TileBrush { Off, Add, Erase, Block, Unblock, Cost };
struct EditorState {
    bool enabled = false, running = false, step = false, resetLayout = false;
    bool viewportHovered = false, viewportFocused = false, viewportVisible = false;
    bool captureMouse = false, focusSelection = false, snap = false;
    bool gamePaused = false; // the play HUD's pause menu is open: free the mouse, stop the game
    float moveSpeed = 12, sensitivity = 0.7f, snapDistance = .5f;
    SceneObject selection = SceneObject::NPC;
    TransformTool tool = TransformTool::Move;
    ImVec2 viewportOrigin{}, viewportSize{};
    TileBrush tileBrush = TileBrush::Off;
    float brushCost = 1;
    bool placingLabel = false, showLabels = true;
    std::string selectedLabel, movingLabel;
    char labelName[129] = "Village X";
    // Props: pick a catalog model, then click the ground to place it.
    int propCatalogIndex = 0;
    bool placingProp = false;
    std::string selectedProp;
    Camera camera{{0, 40, 58}, {0, -0.6f, -0.8f}, {0, 1, 0}}; // overview of the village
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
