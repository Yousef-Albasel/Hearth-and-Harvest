#pragma once
#include "ai/Dialogue.h"
#include "ui/UiInput.h"
#include "ui/UiPainter.h"
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

class Scene;
struct GLFWwindow;

// The play HUD, drawn by the game itself (ui/UiPainter), not ImGui: the clock and purse,
// interaction hints, the trade panel, the conversation panel with its text box, and the
// speech bubbles over villagers' heads. Presentation only: the talk itself is ai::Dialogue.
class GameHUD {
public:
    // Needs the GL context. Call ui::InstallInput(window) once before ImGui's GLFW backend.
    void Init(GLFWwindow* window);
    // Every frame (also in the editor, so typing there never reaches the chat box later).
    void Draw(Scene& scene, const glm::mat4& viewProjection, int width, int height, bool visible);

    // The pieces, fed plain data (Draw fills these from the scene; tools/hud_preview.cpp uses them directly).
    struct StatusView { std::string clock; int money = 0, seeds = 0, crops = 0; std::string modelStatus;
                       std::string seedLine, cropLine; }; // "Carrot seeds: 5", "3 wheat, 2 pumpkins" (empty: not shown)
    struct TradeView { struct Deal { std::string label; int coins; bool possible; }; std::string title; std::vector<Deal> deals; int selected = -1; };
    struct ChatView {
        std::string name;
        const std::vector<ai::ChatLine>* lines = nullptr;
        bool replying = false;
        std::string modelStatus;    // empty once the model is ready
        std::string timing;
    };
    enum class ChatAction { None, Send, Leave };
    void BeginFrame(int width, int height, double now);
    void EndFrame();
    void Status(const StatusView& view);
    void Hint(const std::string& hint);
    void Trade(const TradeView& view);
    // The farm tile the player looks at: whose field, the crop, its growth and water (bottom right).
    struct TileView {
        std::string title;          // "Pumpkin" / "Tilled soil"
        std::string owner;          // "Your field", "Mara's farm"
        std::string state;          // "Growing", "Ripe", "Needs water"...
        float growth = -1;          // 0..1, -1: no bar
        std::string growthText;     // "Young plant", "Ripe in 5 h 20 min"
        float water = -1;           // 0..1, -1: no bar
        std::string waterText;      // "Dry in 3 h", "Dry"
        std::string warning;        // "Withers in 4 h without water" ("" = none)
    };
    void TilePanel(const TileView& view);
    // Asleep: the screen dims, the clock races, Space wakes.
    void SleepOverlay(const std::string& clock, float slept);
    // A thin outline round the targeted tile, from its four corners on screen.
    void TileOutline(const glm::vec2 corners[4], float alpha);
    // Applies the frame's typing; Send: say field.text (clear it once the dialogue takes it).
    ChatAction Chat(const ChatView& view, const ui::InputFrame& input);
    // age: seconds since the bubble appeared; fade: 0..1 (distance and time left).
    void SpeechBubble(glm::vec2 anchor, const std::string& name, const std::string& text, float age, float fade);
    void ThinkingBubble(glm::vec2 anchor);
    ui::TextField field;

    // Esc while playing (and not talking): the game pauses under a menu. Draw handles it with the scene;
    // the menu's own drawing is PauseMenu (also used by tools/hud_preview.cpp).
    enum class MenuAction { None, Resume, Save, Load, Quit };
    struct MenuView { std::string note; bool hasSave = false; }; // note: "Game saved (Day 3, 08:15)"
    MenuAction PauseMenu(const MenuView& view, const ui::InputFrame& input);
    bool MenuOpen() const { return menuOpen; }
    // F8 in a conversation: an ImGui window with the exact prompts sent to the villager's model
    // (system prompt, memories, world facts, history) and its raw replies. The mouse is free while open.
    bool PromptDebugOpen() const { return promptDebug; }

private:
    GLFWwindow* window = nullptr;
    ui::UiPainter painter;
    double now = 0;
    bool chatWasOpen = false;
    bool menuOpen = false;
    bool promptDebug = false;
    std::string promptDebugNpc;     // whose prompts the window shows ("" = whoever the player talks to)
    int menuChoice = 0;             // highlighted row
    bool mouseWasDown = false;
    glm::vec2 lastMouse{-1};
    std::string menuNote;
    double menuNoteAt = 0;
    float chatScroll = 0;           // pixels up from the newest line
    double chatOpenedAt = 0;
    struct SeenBubble { std::string text; double since = 0; };
    std::map<std::string, SeenBubble> seenBubbles;
    std::unordered_map<std::string, std::vector<std::string>> wrapCache;
    float s = 1;                    // HUD scale

    const std::vector<std::string>& Wrapped(ui::FontId font, const std::string& text, float width);
    float KeyCap(glm::vec2 pos, const std::string& key, float alpha, ui::FontId font = ui::FontId::Small, float height = 0);
    void DrawChat(Scene& scene, const ui::InputFrame& input);
    void DrawPromptDebug(Scene& scene);
    void DrawBubbles(Scene& scene, const glm::mat4& viewProjection);
    void DrawFarmTile(Scene& scene, const glm::mat4& viewProjection);
    void DrawBubble(glm::vec2 anchor, const std::string& name, const std::vector<std::string>& lines,
                    size_t reveal, float alpha, float rise, bool thinking);
};
