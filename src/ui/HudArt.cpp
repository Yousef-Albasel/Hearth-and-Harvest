#include "HudArt.h"
#include <algorithm>
#include <cmath>

namespace ui::art {
namespace {
constexpr float Pi = 3.14159265f;
glm::vec4 Fade(glm::vec4 c, float a) { c.a *= a; return c; }
glm::vec2 Dir(float angle) { return {std::cos(angle), std::sin(angle)}; }
}

glm::vec4 Rgb(int r, int g, int b, float a) { return {r / 255.0f, g / 255.0f, b / 255.0f, a}; }

void Frame(UiPainter& p, glm::vec2 min, glm::vec2 max, float radius, float s, float alpha) {
    const glm::vec4 top = Rgb(84, 54, 34, .97f), bottom = Rgb(56, 35, 22, .97f);
    p.Shadow(min + glm::vec2(0, 7 * s), max + glm::vec2(0, 7 * s), radius, 22 * s, Rgb(0, 0, 0, .45f * alpha));
    p.Box(min, max, radius, Rgb(52, 30, 16, alpha), Rgb(36, 20, 10, alpha));
    p.Box(min + 1.5f * s, max - 1.5f * s, radius - 1.5f * s, Rgb(230, 178, 98, alpha), Rgb(166, 106, 48, alpha));
    p.Box(min + 3.5f * s, max - 3.5f * s, radius - 3.5f * s, Rgb(54, 32, 18, alpha));
    p.Box(min + 5 * s, max - 5 * s, radius - 5 * s, Fade(top, alpha), Fade(bottom, alpha));
    // A fine gold line inside the edge, filled again with the panel's gradient at that height.
    const float inset = 10 * s, h = (max.y - min.y) - 10 * s;
    auto at = [&](float y) { return glm::mix(top, bottom, std::clamp((y - min.y - 5 * s) / h, 0.0f, 1.0f)); };
    p.Box(min + inset, max - inset, std::max(2 * s, radius - inset), Rgb(214, 162, 88, .55f * alpha));
    p.Box(min + inset + 1.2f * s, max - inset - 1.2f * s, std::max(1 * s, radius - inset - 1.2f * s),
          Fade(at(min.y + inset), alpha), Fade(at(max.y - inset), alpha));
    const float d = inset + std::max(0.0f, radius - inset) * .3f;
    for (glm::vec2 c : {glm::vec2(min.x + d, min.y + d), glm::vec2(max.x - d, min.y + d),
                        glm::vec2(min.x + d, max.y - d), glm::vec2(max.x - d, max.y - d)})
        Diamond(p, c, 3.2f * s, Rgb(232, 184, 104, alpha));
}

void Plate(UiPainter& p, glm::vec2 min, glm::vec2 max, float s, glm::vec4 top, glm::vec4 bottom, float alpha) {
    const float r = (max.y - min.y) * .5f;
    p.Shadow(min + glm::vec2(0, 4 * s), max + glm::vec2(0, 4 * s), r, 10 * s, Rgb(0, 0, 0, .4f * alpha));
    p.Box(min, max, r, Rgb(52, 30, 16, alpha));
    p.Box(min + 1.3f * s, max - 1.3f * s, r - 1.3f * s, Rgb(232, 180, 100, alpha), Rgb(168, 108, 50, alpha));
    p.Box(min + 3 * s, max - 3 * s, r - 3 * s, Fade(top, alpha), Fade(bottom, alpha));
}

void Diamond(UiPainter& p, glm::vec2 c, float r, glm::vec4 color) {
    p.RotatedBox(c, glm::vec2(r * .72f), r * .12f, Pi * .25f, color);
}

void Divider(UiPainter& p, float x0, float x1, float y, float s, float alpha) {
    const float mid = (x0 + x1) * .5f;
    p.Box({x0, y - .6f * s}, {mid - 7 * s, y + .6f * s}, .6f * s, Rgb(214, 162, 88, .6f * alpha));
    p.Box({mid + 7 * s, y - .6f * s}, {x1, y + .6f * s}, .6f * s, Rgb(214, 162, 88, .6f * alpha));
    Diamond(p, {mid, y}, 3.5f * s, Rgb(232, 184, 104, alpha));
}

void Sprig(UiPainter& p, glm::vec2 base, float angle, float length, float bend, float s, glm::vec4 light, glm::vec4 dark, float alpha) {
    const int steps = 10;
    glm::vec2 at = base;
    float heading = angle;
    const float step = length / steps;
    for (int i = 0; i < steps; ++i) { // the stem
        const glm::vec2 next = at + Dir(heading) * step;
        p.RotatedBox((at + next) * .5f, {step * .6f, std::max(1.0f * s, length * .035f)}, length, heading, Fade(dark, alpha));
        at = next;
        heading += bend / steps;
        const float t = float(i + 1) / steps;
        if (i % 2 == 1 && i < steps - 1) { // a pair of leaves at every other joint
            const float leaf = length * .36f * (1 - .4f * t);
            for (int side : {-1, 1}) {
                const float a = heading + side * .7f;
                p.RotatedBox(at + Dir(a) * leaf * .5f, {leaf * .5f, leaf * .24f}, leaf * .24f, a,
                             Fade(side < 0 ? light : glm::mix(light, dark, .35f), alpha), Fade(dark, alpha));
            }
        }
    }
    const float leaf = length * .26f;
    p.RotatedBox(at + Dir(heading) * leaf * .45f, {leaf * .5f, leaf * .24f}, leaf * .24f, heading, Fade(light, alpha), Fade(dark, alpha));
}

void Coin(UiPainter& p, glm::vec2 c, float size, float alpha) {
    const float r = size * .5f;
    p.Circle(c, r, Rgb(160, 104, 28, alpha));
    p.Circle(c, r * .86f, Rgb(255, 226, 116, alpha), Rgb(224, 160, 44, alpha));
    p.Circle(c, r * .6f, Rgb(214, 150, 40, alpha), Rgb(246, 196, 84, alpha));
    p.Circle(c, r * .5f, Rgb(255, 220, 104, alpha), Rgb(236, 178, 60, alpha));
    p.Circle(c - glm::vec2(r * .28f, r * .3f), r * .16f, Rgb(255, 246, 200, .7f * alpha));
}

void Sun(UiPainter& p, glm::vec2 c, float size, float alpha) {
    const float r = size * .27f;
    p.Circle(c, size * .5f, Rgb(255, 210, 90, .12f * alpha));
    for (int i = 0; i < 8; ++i) {
        const float a = i * Pi / 4;
        p.RotatedBox(c + Dir(a) * size * .4f, {size * .085f, size * .035f}, size * .035f, a, Rgb(255, 204, 70, alpha));
    }
    p.Circle(c, r, Rgb(255, 240, 140, alpha), Rgb(250, 176, 40, alpha));
}

void Moon(UiPainter& p, glm::vec2 c, float size, glm::vec4 background, float alpha) {
    const float r = size * .38f;
    p.Circle(c, size * .5f, Rgb(220, 220, 255, .08f * alpha));
    p.Circle(c, r, Rgb(250, 242, 210, alpha), Rgb(220, 206, 160, alpha));
    p.Circle(c + glm::vec2(r * .45f, -r * .3f), r * .82f, Fade(background, alpha));
}

void Wheat(UiPainter& p, glm::vec2 c, float size, float alpha, glm::vec4 light, glm::vec4 dark) {
    const float heading = -Pi * .5f + .55f; // leaning to the right
    const glm::vec2 up = Dir(heading), bottom = c - up * size * .5f;
    p.RotatedBox(bottom + up * size * .4f, {size * .4f, size * .045f}, size * .045f, heading, Fade(dark, alpha));
    const float grain = size * .14f;
    for (int i = 0; i < 4; ++i) {
        const glm::vec2 at = bottom + up * size * (.42f + i * .13f);
        for (int side : {-1, 1}) {
            const float a = heading + side * .6f;
            p.RotatedBox(at + Dir(a) * grain * .6f, {grain * .72f, grain * .4f}, grain * .4f, a, Fade(light, alpha), Fade(dark, alpha));
        }
    }
    p.RotatedBox(bottom + up * size * .97f, {grain * .72f, grain * .4f}, grain * .4f, heading, Fade(light, alpha), Fade(dark, alpha));
    const float leafA = heading - .9f; // one leaf off the stem
    p.RotatedBox(bottom + up * size * .2f + Dir(leafA) * size * .12f, {size * .14f, size * .04f}, size * .04f, leafA, Fade(dark, alpha));
}

void SeedBag(UiPainter& p, glm::vec2 c, float size, float alpha) {
    const float w = size * .8f, h = size * .62f, bottomY = c.y + size * .48f;
    const glm::vec4 light = Rgb(232, 172, 100, alpha), dark = Rgb(168, 102, 50, alpha), tie = Rgb(110, 62, 28, alpha);
    p.Box({c.x - w * .5f - size * .04f, bottomY - h - size * .04f}, {c.x + w * .5f + size * .04f, bottomY + size * .02f}, size * .3f, Rgb(96, 56, 26, alpha));
    p.Box({c.x - w * .5f, bottomY - h}, {c.x + w * .5f, bottomY}, size * .28f, light, dark);
    p.Box({c.x - size * .2f, bottomY - h - size * .16f}, {c.x + size * .2f, bottomY - h + size * .06f}, size * .06f, light, dark);
    p.Box({c.x - size * .28f, bottomY - h - size * .3f}, {c.x + size * .28f, bottomY - h - size * .12f}, size * .08f, light, dark);
    p.Box({c.x - size * .22f, bottomY - h - size * .14f}, {c.x + size * .22f, bottomY - h - size * .07f}, size * .03f, tie);
    for (glm::vec2 o : {glm::vec2(-.12f, -.24f), glm::vec2(.1f, -.28f), glm::vec2(-.01f, -.12f)})
        p.RotatedBox(glm::vec2(c.x, bottomY) + o * size, {size * .065f, size * .045f}, size * .045f, .5f,
                     Rgb(255, 226, 140, alpha), Rgb(214, 160, 60, alpha));
}

void Awning(UiPainter& p, glm::vec2 min, glm::vec2 max, float s, float alpha) {
    const int stripes = 7;
    const float w = (max.x - min.x) / stripes, barH = (max.y - min.y) * .24f;
    const float bodyBottom = max.y - w * .5f;
    p.Shadow(min + glm::vec2(0, 4 * s), max + glm::vec2(0, 4 * s), w * .5f, 10 * s, Rgb(0, 0, 0, .35f * alpha));
    for (int i = 0; i < stripes; ++i) {
        const bool red = i % 2 == 0;
        const glm::vec4 top = red ? Rgb(200, 66, 60, alpha) : Rgb(248, 230, 200, alpha);
        const glm::vec4 low = red ? Rgb(158, 42, 40, alpha) : Rgb(222, 196, 156, alpha);
        const float x = min.x + i * w;
        p.Circle({x + w * .5f, bodyBottom}, w * .5f, low);
        p.Box({x, min.y + barH * .5f}, {x + w + (i + 1 < stripes ? 1.0f : 0.0f), bodyBottom}, 0, top, low);
    }
    p.Box(min - glm::vec2(2 * s, 0), {max.x + 2 * s, min.y + barH}, barH * .5f, Rgb(232, 180, 100, alpha), Rgb(150, 92, 42, alpha));
    p.Box(min + glm::vec2(-.5f * s, 1.5f * s), {max.x + .5f * s, min.y + barH - 1.5f * s}, barH * .5f, Rgb(126, 74, 38, alpha), Rgb(90, 52, 26, alpha));
}

} // namespace ui::art
