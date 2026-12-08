// Draws the play HUD (ui/GameHUD) with sample data in a hidden window and saves PNGs, so the
// chat panel and speech bubbles can be checked without launching the game.
// Run from build: bin\Debug\hud-preview.exe  ->  hud-chat.png, hud-explore.png, hud-1080p.png, hud-menu.png
#include "Vendor/Window.h"
#include "ui/GameHUD.h"
#include <algorithm>
#include <cstdio>
#include <vector>

namespace {
unsigned Crc(const unsigned char* data, size_t n, unsigned crc = 0xFFFFFFFFu) {
    for (size_t i = 0; i < n; ++i) {
        crc ^= data[i];
        for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return crc;
}
void Be32(std::vector<unsigned char>& out, unsigned v) { for (int i = 3; i >= 0; --i) out.push_back((v >> (i * 8)) & 0xFF); }
void Chunk(std::vector<unsigned char>& out, const char* type, const std::vector<unsigned char>& data) {
    Be32(out, unsigned(data.size()));
    std::vector<unsigned char> body(type, type + 4);
    body.insert(body.end(), data.begin(), data.end());
    out.insert(out.end(), body.begin(), body.end());
    Be32(out, Crc(body.data(), body.size()) ^ 0xFFFFFFFFu);
}
// An uncompressed (stored) PNG: big, but needs no zlib.
void SavePng(const char* path, int w, int h, const std::vector<unsigned char>& rgba) {
    std::vector<unsigned char> raw;
    for (int y = h - 1; y >= 0; --y) { // GL rows start at the bottom
        raw.push_back(0);
        raw.insert(raw.end(), rgba.begin() + size_t(y) * w * 4, rgba.begin() + size_t(y + 1) * w * 4);
    }
    std::vector<unsigned char> z{0x78, 0x01};
    for (size_t i = 0; i < raw.size(); i += 65535) {
        const size_t n = std::min<size_t>(65535, raw.size() - i);
        z.push_back(i + n == raw.size() ? 1 : 0);
        z.push_back(n & 0xFF); z.push_back(n >> 8); z.push_back(~n & 0xFF); z.push_back((~n >> 8) & 0xFF);
        z.insert(z.end(), raw.begin() + i, raw.begin() + i + n);
    }
    unsigned a = 1, b = 0;
    for (unsigned char c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
    Be32(z, (b << 16) | a);
    std::vector<unsigned char> png{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'}, ihdr;
    Be32(ihdr, w); Be32(ihdr, h);
    ihdr.insert(ihdr.end(), {8, 6, 0, 0, 0});
    Chunk(png, "IHDR", ihdr); Chunk(png, "IDAT", z); Chunk(png, "IEND", {});
    if (FILE* f = std::fopen(path, "wb")) { std::fwrite(png.data(), 1, png.size(), f); std::fclose(f); std::printf("wrote %s\n", path); }
}

struct Target {
    unsigned fbo = 0, color = 0;
    Target(int w, int h) {
        glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glGenTextures(1, &color); glBindTexture(GL_TEXTURE_2D, color);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    }
    ~Target() { glBindFramebuffer(GL_FRAMEBUFFER, 0); glDeleteTextures(1, &color); glDeleteFramebuffers(1, &fbo); }
};

// A stand-in for the 3D world: sky and grass by scissored clears (the HUD painter draws only the HUD).
void Scenery(int w, int h) {
    glEnable(GL_SCISSOR_TEST);
    const int bands = 24;
    for (int i = 0; i < bands; ++i) {
        const float t = float(i) / bands;
        glScissor(0, int(h * .45f + h * .55f * t), w, h / bands + 2);
        glClearColor(.62f - .25f * t, .76f - .2f * t, .88f - .08f * t, 1); glClear(GL_COLOR_BUFFER_BIT);
        glScissor(0, int(h * .45f * t), w, int(h * .45f / bands) + 2);
        glClearColor(.30f + .12f * t, .45f + .12f * t, .22f + .06f * t, 1); glClear(GL_COLOR_BUFFER_BIT);
    }
    glDisable(GL_SCISSOR_TEST);
}

void Shoot(GameHUD& hud, int w, int h, const char* path, bool chat, bool replying = false, bool menu = false) {
    Target target(w, h);
    glViewport(0, 0, w, h);
    static std::vector<ai::ChatLine> lines = {
        {false, "(Bram looks up from the fence he is mending.)"},
        {true, "Morning, Bram! How are the turnips coming along?"},
        {false, "Slow, if you must know. The rain skipped my field again, and Godric wants twice the price for seed this week."},
        {true, "I've got spare seeds. Want five?"},
        {false, "Five seeds from a stranger who just moved in? Hah. Well, I won't say no. What do you want for them"},
    };
    GameHUD::ChatView view{"Bram", &lines, replying, "", "first word 0.31 s, 42 tok/s"};
    // Two frames: the first opens the chat (ignoring that frame's keys), the second types into it.
    for (int frame = 0; frame < 2; ++frame) {
        Scenery(w, h);
        hud.BeginFrame(w, h, 10.0 + frame * 1.2);
        hud.SpeechBubble({w * .22f, h * .40f}, "Edda", "Did you hear? Wren was seen by the mill again after dark.", 3.0f, .95f);
        hud.SpeechBubble({w * .80f, h * .36f}, "Hal", "Hm. I'll keep an eye on the mill tonight.", 1.0f, .7f);
        hud.Status({"Day 3, 08:15", 42, 8, 3, chat ? "" : "Loading the language model..."});
        if (chat) {
            if (replying) hud.ThinkingBubble({w * .5f, h * .30f});
            ui::InputFrame input;
            if (frame == 1) input.keys.push_back({0, 0, "Some bread from the tavern would do"});
            hud.Chat(view, input);
        } else {
            hud.Trade({"Godric\xE2\x80\x99s Stall", {{"Sell all crops (3)", 36, true}, {"Sell 1 crop", 12, true},
                                                   {"Buy 1 seed", -2, true}, {"Buy 5 seeds", -10, false}}, 1});
            hud.Hint("[E] Talk to Bram");
        }
        if (menu) hud.PauseMenu({"Game saved (Day 3, 08:15)", true}, {});
        hud.EndFrame();
    }
    std::vector<unsigned char> pixels(size_t(w) * h * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
    SavePng(path, w, h, pixels);
}
} // namespace

int main() {
    Window window(1440, 900, "hud-preview", false);
    if (!window.GetWindow()) return 1;
    {
        GameHUD hud; hud.Init(window.GetWindow());
        Shoot(hud, 1440, 900, "hud-chat.png", true);
        GameHUD fresh; fresh.Init(window.GetWindow());
        Shoot(fresh, 1440, 900, "hud-explore.png", false);
        GameHUD big; big.Init(window.GetWindow());
        Shoot(big, 1920, 1080, "hud-1080p.png", true, true);
        GameHUD paused; paused.Init(window.GetWindow());
        Shoot(paused, 1440, 900, "hud-menu.png", false, false, true);
    }
    glfwTerminate();
    return 0;
}
