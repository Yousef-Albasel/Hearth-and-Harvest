#pragma once
#include <string>
#include <vector>

struct GLFWwindow;

// Keyboard and wheel input for the play HUD's text box, straight from GLFW (not through ImGui).
namespace ui {

struct KeyPress { int key, mods; std::string text; }; // key 0: typed text
struct InputFrame {
    std::vector<KeyPress> keys;     // presses, auto-repeats and typed text (UTF-8) since the last frame, in order
    float scroll = 0;               // mouse wheel, lines (up is positive)
    bool Pressed(int key) const;
};

// Installs the GLFW callbacks. Call before ImGui_ImplGlfw_InitForOpenGL, which chains to them.
void InstallInput(GLFWwindow* window);
// Everything received since the previous call.
InputFrame TakeInput();

// A one-line text field: caret, editing keys and clipboard paste.
struct TextField {
    std::string text;
    size_t caret = 0;               // byte offset
    size_t maxBytes = 300;
    double lastEdit = 0;            // for the caret blink
    // Applies typing and editing keys; returns true when Enter was pressed.
    bool Apply(const InputFrame& input, GLFWwindow* window, double now);
    void Clear() { text.clear(); caret = 0; }
};

} // namespace ui
