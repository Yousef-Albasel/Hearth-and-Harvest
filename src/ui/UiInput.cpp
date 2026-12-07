#include "UiInput.h"
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <algorithm>

namespace ui {
namespace {
InputFrame pending;

void AppendUtf8(std::string& out, unsigned c) {
    if (c < 0x80) out += char(c);
    else if (c < 0x800) { out += char(0xC0 | (c >> 6)); out += char(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { out += char(0xE0 | (c >> 12)); out += char(0x80 | ((c >> 6) & 0x3F)); out += char(0x80 | (c & 0x3F)); }
    else { out += char(0xF0 | (c >> 18)); out += char(0x80 | ((c >> 12) & 0x3F)); out += char(0x80 | ((c >> 6) & 0x3F)); out += char(0x80 | (c & 0x3F)); }
}
void OnChar(GLFWwindow*, unsigned c) {
    if (c < 32 || c == 127) return;
    if (pending.keys.empty() || pending.keys.back().key != 0) pending.keys.push_back({0, 0, {}});
    AppendUtf8(pending.keys.back().text, c);
}
void OnKey(GLFWwindow*, int key, int, int action, int mods) {
    if (action == GLFW_PRESS || action == GLFW_REPEAT) pending.keys.push_back({key, mods, {}});
}
void OnScroll(GLFWwindow*, double, double y) { pending.scroll += float(y); }

bool Continuation(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }
size_t PreviousChar(const std::string& s, size_t at) {
    if (at == 0) return 0;
    do --at; while (at > 0 && Continuation(s[at]));
    return at;
}
size_t NextChar(const std::string& s, size_t at) {
    if (at >= s.size()) return s.size();
    do ++at; while (at < s.size() && Continuation(s[at]));
    return at;
}
size_t PreviousWord(const std::string& s, size_t at) {
    while (at > 0 && s[at - 1] == ' ') --at;
    while (at > 0 && s[at - 1] != ' ') --at;
    return at;
}
size_t NextWord(const std::string& s, size_t at) {
    while (at < s.size() && s[at] != ' ') ++at;
    while (at < s.size() && s[at] == ' ') ++at;
    return at;
}
} // namespace

bool InputFrame::Pressed(int key) const {
    return std::any_of(keys.begin(), keys.end(), [&](const KeyPress& k) { return k.key == key && key != 0; });
}

void InstallInput(GLFWwindow* window) {
    glfwSetCharCallback(window, OnChar);
    glfwSetKeyCallback(window, OnKey);
    glfwSetScrollCallback(window, OnScroll);
}

InputFrame TakeInput() {
    InputFrame frame = std::move(pending);
    pending = {};
    return frame;
}

bool TextField::Apply(const InputFrame& input, GLFWwindow* window, double now) {
    caret = std::min(caret, text.size());
    auto insert = [&](std::string piece) {
        piece.erase(std::remove_if(piece.begin(), piece.end(), [](char c) { return c == '\n' || c == '\r' || c == '\t'; }), piece.end());
        if (text.size() + piece.size() > maxBytes) {
            size_t keep = maxBytes > text.size() ? maxBytes - text.size() : 0;
            while (keep > 0 && keep < piece.size() && Continuation(piece[keep])) --keep;
            piece.resize(keep);
        }
        text.insert(caret, piece);
        caret += piece.size();
    };
    bool entered = false;
    const bool edited = !input.keys.empty();
    for (const auto& k : input.keys) {
        const bool word = (k.mods & GLFW_MOD_CONTROL) != 0;
        switch (k.key) {
        case 0: insert(k.text); break;
        case GLFW_KEY_ENTER: case GLFW_KEY_KP_ENTER: entered = true; break;
        case GLFW_KEY_BACKSPACE: {
            const size_t from = word ? PreviousWord(text, caret) : PreviousChar(text, caret);
            text.erase(from, caret - from); caret = from; break;
        }
        case GLFW_KEY_DELETE: {
            const size_t to = word ? NextWord(text, caret) : NextChar(text, caret);
            text.erase(caret, to - caret); break;
        }
        case GLFW_KEY_LEFT: caret = word ? PreviousWord(text, caret) : PreviousChar(text, caret); break;
        case GLFW_KEY_RIGHT: caret = word ? NextWord(text, caret) : NextChar(text, caret); break;
        case GLFW_KEY_HOME: caret = 0; break;
        case GLFW_KEY_END: caret = text.size(); break;
        case GLFW_KEY_V:
            if (word && window) if (const char* clip = glfwGetClipboardString(window)) insert(clip);
            break;
        default: break;
        }
    }
    if (edited) lastEdit = now;
    return entered;
}

} // namespace ui
