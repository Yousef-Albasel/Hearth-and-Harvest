#include "UiPainter.h"
#include "Vendor/Shader.h"
#include <GL/glew.h>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>

// stb_truetype ships with ImGui; this copy is private to this file (STBTT_STATIC) and shares nothing with it.
#define STBRP_STATIC
#define STB_RECT_PACK_IMPLEMENTATION
#include "Vendor/imgui/imstb_rectpack.h"
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "Vendor/imgui/imstb_truetype.h"

namespace ui {

struct UiPainter::Face {
    std::vector<unsigned char> data;
    stbtt_fontinfo info{};
};

namespace {
// The HUD's typefaces: a game-local font in assets/fonts wins, then the Windows fonts.
struct FontSpec { const char* files[3]; float size; };
const FontSpec Specs[int(FontId::Count)] = {
    {{"ui-regular.ttf", "georgia.ttf", "segoeui.ttf"}, 19},   // Body
    {{"ui-bold.ttf", "georgiab.ttf", "segoeuib.ttf"}, 21},    // Bold
    {{"ui-italic.ttf", "georgiai.ttf", "segoeuii.ttf"}, 17},  // Italic
    {{"ui-small.ttf", "segoeui.ttf", "georgia.ttf"}, 14},     // Small
    {{"ui-regular.ttf", "georgia.ttf", "segoeui.ttf"}, 17},   // BubbleText
    {{"ui-bold.ttf", "georgiab.ttf", "segoeuib.ttf"}, 15},    // BubbleName
    {{"ui-bold.ttf", "georgiab.ttf", "segoeuib.ttf"}, 28},    // Title
};

std::vector<unsigned char> ReadFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    return std::vector<unsigned char>(std::istreambuf_iterator<char>(in), {});
}
std::vector<unsigned char> LoadFontFile(const FontSpec& spec, std::string& used) {
    for (const char* file : spec.files) {
        for (const std::string dir : {"../assets/fonts/", "assets/fonts/", "C:/Windows/Fonts/"}) {
            auto data = ReadFile(dir + file);
            if (!data.empty()) { used = dir + file; return data; }
        }
    }
    return {};
}
// Latin-1 plus the typographic marks a model likes to write (curly quotes, dashes, ellipsis).
const int Extra[] = {0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026};
} // namespace

const Font::Glyph* Font::Find(unsigned c) const {
    auto it = glyphs.find(c);
    if (it != glyphs.end()) return &it->second;
    it = glyphs.find('?');
    return it != glyphs.end() ? &it->second : nullptr;
}

size_t NextCodepoint(const std::string& s, size_t i, unsigned& c) {
    const unsigned char b = s[i];
    int n = b < 0x80 ? 0 : (b >> 5) == 6 ? 1 : (b >> 4) == 14 ? 2 : (b >> 3) == 30 ? 3 : -1;
    if (n == 0) { c = b; return i + 1; }
    if (n < 0 || i + n >= s.size()) { c = '?'; return i + 1; }
    c = b & (0x3F >> n);
    for (int k = 1; k <= n; ++k) c = (c << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
    return i + n + 1;
}

UiPainter::UiPainter() = default;
UiPainter::~UiPainter() {
    if (vbo) glDeleteBuffers(1, &vbo);
    if (vao) glDeleteVertexArrays(1, &vao);
    if (atlas) glDeleteTextures(1, &atlas);
}

void UiPainter::Init() {
    shader = std::make_unique<Shader>("../src/res/shaders/ui.shader");
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    const GLsizei stride = sizeof(Vertex);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, pos));
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, uv));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, color));
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, shape));
    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, local));
    glBindVertexArray(0);
    // Each distinct file is loaded once; fonts that share a file share its face.
    std::vector<std::string> paths;
    for (int i = 0; i < int(FontId::Count); ++i) {
        std::string used;
        auto data = LoadFontFile(Specs[i], used);
        if (data.empty()) { std::cerr << "[ui] no font found for HUD font " << i << "\n"; continue; }
        const auto known = std::find(paths.begin(), paths.end(), used);
        if (known != paths.end()) { fonts[i].face = int(known - paths.begin()); continue; }
        auto face = std::make_unique<Face>();
        face->data = std::move(data);
        if (!stbtt_InitFont(&face->info, face->data.data(), stbtt_GetFontOffsetForIndex(face->data.data(), 0))) {
            std::cerr << "[ui] cannot read font " << used << "\n"; continue;
        }
        fonts[i].face = int(faces.size());
        faces.push_back(std::move(face));
        paths.push_back(used);
    }
}

void UiPainter::Bake(float scale) {
    bakedScale = scale;
    for (int size = 512; size <= 4096; size *= 2) {
        std::vector<unsigned char> pixels(size_t(size) * size);
        stbtt_pack_context pack;
        if (!stbtt_PackBegin(&pack, pixels.data(), size, size, 0, 1, nullptr)) return;
        stbtt_PackSetOversampling(&pack, 2, 2);
        bool fits = true;
        std::vector<stbtt_packedchar> latin[int(FontId::Count)], extra[int(FontId::Count)];
        for (int i = 0; i < int(FontId::Count) && fits; ++i) {
            if (fonts[i].face < 0) continue;
            const float px = std::round(Specs[i].size * scale);
            latin[i].resize(224); extra[i].resize(std::size(Extra));
            stbtt_pack_range ranges[2]{};
            ranges[0].font_size = px; ranges[0].first_unicode_codepoint_in_range = 32;
            ranges[0].num_chars = 224; ranges[0].chardata_for_range = latin[i].data();
            ranges[1].font_size = px; ranges[1].array_of_unicode_codepoints = const_cast<int*>(Extra);
            ranges[1].num_chars = int(std::size(Extra)); ranges[1].chardata_for_range = extra[i].data();
            fits = stbtt_PackFontRanges(&pack, faces[fonts[i].face]->data.data(), 0, ranges, 2) != 0;
        }
        stbtt_PackEnd(&pack);
        if (!fits) continue;
        for (int i = 0; i < int(FontId::Count); ++i) {
            Font& f = fonts[i];
            f.glyphs.clear();
            if (f.face < 0) continue;
            const auto& info = faces[f.face]->info;
            f.size = std::round(Specs[i].size * scale);
            const float s = stbtt_ScaleForPixelHeight(&info, f.size);
            int ascent, descent, gap; stbtt_GetFontVMetrics(&info, &ascent, &descent, &gap);
            f.ascent = ascent * s; f.descent = -descent * s;
            f.lineHeight = std::round((ascent - descent + gap) * s * 1.08f);
            auto add = [&](unsigned c, const stbtt_packedchar& p) {
                f.glyphs[c] = {float(p.x0) / size, float(p.y0) / size, float(p.x1) / size, float(p.y1) / size,
                               p.xoff, p.yoff, p.xoff2, p.yoff2, p.xadvance};
            };
            for (int k = 0; k < 224; ++k) add(32 + k, latin[i][k]);
            for (size_t k = 0; k < std::size(Extra); ++k) add(Extra[k], extra[i][k]);
        }
        if (!atlas) glGenTextures(1, &atlas);
        glBindTexture(GL_TEXTURE_2D, atlas);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, size, size, 0, GL_RED, GL_UNSIGNED_BYTE, pixels.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return;
    }
    std::cerr << "[ui] the HUD fonts do not fit a 4096 atlas\n";
}

float UiPainter::Kern(const Font& font, unsigned a, unsigned b) const {
    if (font.face < 0 || !a) return 0;
    const auto& info = faces[font.face]->info;
    return stbtt_GetCodepointKernAdvance(&info, int(a), int(b)) * stbtt_ScaleForPixelHeight(&info, font.size);
}

void UiPainter::Begin(int w, int h, float scale) {
    width = w; height = h;
    if (std::abs(scale - bakedScale) > .04f) Bake(scale);
    vertices.clear();
    clips.clear();
    glViewport(0, 0, w, h); // into whatever framebuffer is bound (the window's in the game)
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

void UiPainter::End() {
    Flush();
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

void UiPainter::Flush() {
    if (vertices.empty() || !shader) { vertices.clear(); return; }
    shader->Bind();
    shader->SetUniformMat4f("projection", glm::ortho(0.0f, float(width), float(height), 0.0f));
    shader->SetUniform1i("atlas", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(vertices.size()));
    glBindVertexArray(0);
    vertices.clear();
}

void UiPainter::ApplyClip() {
    if (clips.empty()) { glDisable(GL_SCISSOR_TEST); return; }
    const auto& c = clips.back();
    glEnable(GL_SCISSOR_TEST);
    glScissor(c.x, height - c.w, std::max(0, c.z - c.x), std::max(0, c.w - c.y));
}
void UiPainter::PushClip(glm::vec2 min, glm::vec2 max) {
    Flush();
    glm::ivec4 c{int(std::floor(min.x)), int(std::floor(min.y)), int(std::ceil(max.x)), int(std::ceil(max.y))};
    if (!clips.empty()) {
        const auto& p = clips.back();
        c = {std::max(c.x, p.x), std::max(c.y, p.y), std::min(c.z, p.z), std::min(c.w, p.w)};
    }
    clips.push_back(c);
    ApplyClip();
}
void UiPainter::PopClip() {
    Flush();
    if (!clips.empty()) clips.pop_back();
    ApplyClip();
}

float UiPainter::TextWidth(FontId id, const std::string& text, size_t begin, size_t end) const {
    const Font& font = fonts[int(id)];
    end = std::min(end, text.size());
    float x = 0; unsigned previous = 0;
    for (size_t i = begin; i < end;) {
        unsigned c; i = NextCodepoint(text, i, c);
        const auto* g = font.Find(c);
        if (!g) continue;
        x += Kern(font, previous, c) + g->advance;
        previous = c;
    }
    return x;
}

std::vector<std::string> UiPainter::Wrap(FontId id, const std::string& text, float maxWidth) const {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < text.size()) {
        const size_t newline = text.find('\n', start);
        const size_t paragraphEnd = newline == std::string::npos ? text.size() : newline;
        std::string line;
        size_t i = start;
        while (i < paragraphEnd) {
            size_t wordEnd = text.find(' ', i);
            if (wordEnd == std::string::npos || wordEnd > paragraphEnd) wordEnd = paragraphEnd;
            const std::string word = text.substr(i, wordEnd - i);
            const std::string candidate = line.empty() ? word : line + " " + word;
            if (TextWidth(id, candidate) <= maxWidth || line.empty()) {
                if (line.empty() && TextWidth(id, word) > maxWidth) { // a word wider than the line: cut it
                    std::string piece;
                    for (size_t k = 0; k < word.size();) {
                        unsigned c; const size_t next = NextCodepoint(word, k, c);
                        const std::string more = piece + word.substr(k, next - k);
                        if (!piece.empty() && TextWidth(id, more) > maxWidth) { lines.push_back(piece); piece.clear(); continue; }
                        piece = more; k = next;
                    }
                    line = piece;
                } else line = candidate;
            } else { lines.push_back(line); line = word; }
            i = wordEnd;
            while (i < paragraphEnd && text[i] == ' ') ++i;
        }
        lines.push_back(line);
        start = paragraphEnd + 1;
    }
    if (lines.empty()) lines.push_back("");
    return lines;
}

float UiPainter::Text(FontId id, glm::vec2 pos, const std::string& text, glm::vec4 color) {
    const Font& font = fonts[int(id)];
    if (font.glyphs.empty() || color.a <= 0) return 0;
    const float baseline = std::round(pos.y + font.ascent);
    float x = std::round(pos.x); unsigned previous = 0;
    for (size_t i = 0; i < text.size();) {
        unsigned c; i = NextCodepoint(text, i, c);
        const auto* g = font.Find(c);
        if (!g) continue;
        x += Kern(font, previous, c);
        previous = c;
        if (g->x1 > g->x0) {
            const glm::vec2 a{x + g->x0, baseline + g->y0}, b{x + g->x1, baseline + g->y1};
            const glm::vec4 none(0);
            const Vertex v[4] = {{a, {g->u0, g->v0}, color, none, {}}, {{b.x, a.y}, {g->u1, g->v0}, color, none, {}},
                                 {b, {g->u1, g->v1}, color, none, {}}, {{a.x, b.y}, {g->u0, g->v1}, color, none, {}}};
            vertices.insert(vertices.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
        }
        x += g->advance;
    }
    return x - std::round(pos.x);
}

void UiPainter::Box(glm::vec2 min, glm::vec2 max, float radius, glm::vec4 top, glm::vec4 bottom) {
    if (max.x <= min.x || max.y <= min.y) return;
    const glm::vec2 centre = (min + max) * .5f, half = (max - min) * .5f;
    radius = std::min(radius, std::min(half.x, half.y));
    const glm::vec4 shape{half, radius, .6f};
    const float pad = 1;
    auto vertex = [&](float x, float y) {
        const float t = std::clamp((y - min.y) / (max.y - min.y), 0.0f, 1.0f);
        return Vertex{{x, y}, {}, glm::mix(top, bottom, t), shape, {x - centre.x, y - centre.y, 1}};
    };
    const Vertex a = vertex(min.x - pad, min.y - pad), b = vertex(max.x + pad, min.y - pad),
                 c = vertex(max.x + pad, max.y + pad), d = vertex(min.x - pad, max.y + pad);
    vertices.insert(vertices.end(), {a, b, c, a, c, d});
}

void UiPainter::RotatedBox(glm::vec2 centre, glm::vec2 half, float radius, float angle, glm::vec4 top, glm::vec4 bottom) {
    radius = std::min(radius, std::min(half.x, half.y));
    const glm::vec4 shape{half, radius, .6f};
    const float pad = 1, cs = std::cos(angle), sn = std::sin(angle);
    auto vertex = [&](float lx, float ly) {
        const float t = std::clamp((ly + half.y) / (2 * half.y), 0.0f, 1.0f);
        return Vertex{{centre.x + lx * cs - ly * sn, centre.y + lx * sn + ly * cs}, {}, glm::mix(top, bottom, t), shape, {lx, ly, 1}};
    };
    const float x = half.x + pad, y = half.y + pad;
    const Vertex a = vertex(-x, -y), b = vertex(x, -y), c = vertex(x, y), d = vertex(-x, y);
    vertices.insert(vertices.end(), {a, b, c, a, c, d});
}

void UiPainter::Shadow(glm::vec2 min, glm::vec2 max, float radius, float blur, glm::vec4 color) {
    const glm::vec2 centre = (min + max) * .5f, half = (max - min) * .5f;
    radius = std::min(radius, std::min(half.x, half.y));
    const glm::vec4 shape{half, radius, blur * .5f};
    const float pad = blur + 1;
    auto vertex = [&](float x, float y) { return Vertex{{x, y}, {}, color, shape, {x - centre.x, y - centre.y, 1}}; };
    const Vertex a = vertex(min.x - pad, min.y - pad), b = vertex(max.x + pad, min.y - pad),
                 c = vertex(max.x + pad, max.y + pad), d = vertex(min.x - pad, max.y + pad);
    vertices.insert(vertices.end(), {a, b, c, a, c, d});
}

void UiPainter::Triangle(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec4 color, bool smoothAB) {
    // Barycentric weights: each is 0 on the edge opposite its corner. The weight of c (0 on a-b)
    // is held at 1 when that edge must not be smoothed, so it blends into the box it touches.
    const float hold = smoothAB ? 0.0f : 1.0f;
    vertices.push_back({a, {}, color, {1, 0, hold, 0}, {0, 0, 2}});
    vertices.push_back({b, {}, color, {0, 1, hold, 0}, {0, 0, 2}});
    vertices.push_back({c, {}, color, {0, 0, 1, 0}, {0, 0, 2}});
}

} // namespace ui
