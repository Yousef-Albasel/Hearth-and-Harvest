#pragma once
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class Shader;

// The play HUD's own 2D drawing, on the game's OpenGL context and independent of ImGui
// (which stays the editor's): text from TrueType fonts baked into one glyph atlas,
// rounded boxes with soft shadows and gradients, and smoothed triangles.
// Coordinates are framebuffer pixels, origin top-left.
namespace ui {

enum class FontId { Body, Bold, Italic, Small, BubbleText, BubbleName, Title, Count };

struct Font {
    struct Glyph { float u0, v0, u1, v1, x0, y0, x1, y1, advance; };
    std::unordered_map<unsigned, Glyph> glyphs;
    float size = 0, ascent = 0, descent = 0, lineHeight = 0;
    int face = -1;               // index of the TrueType face, for kerning
    const Glyph* Find(unsigned codepoint) const;
};

// One decoded character of UTF-8 text; returns the next byte offset.
size_t NextCodepoint(const std::string& text, size_t at, unsigned& codepoint);

class UiPainter {
public:
    UiPainter();
    ~UiPainter();
    void Init();
    // scale: HUD size factor (1 at a 900 pixel tall window); the fonts are baked again when it changes.
    void Begin(int width, int height, float scale);
    void End();

    const Font& GetFont(FontId id) const { return fonts[int(id)]; }
    float TextWidth(FontId font, const std::string& text, size_t begin = 0, size_t end = std::string::npos) const;
    // Breaks text into lines no wider than maxWidth (at spaces, or inside a word too long for a line).
    std::vector<std::string> Wrap(FontId font, const std::string& text, float maxWidth) const;
    // Draws one line with its top at pos.y; returns its width.
    float Text(FontId font, glm::vec2 pos, const std::string& text, glm::vec4 color);

    // A box with rounded corners; top and bottom colours make a vertical gradient.
    void Box(glm::vec2 min, glm::vec2 max, float radius, glm::vec4 top, glm::vec4 bottom);
    void Box(glm::vec2 min, glm::vec2 max, float radius, glm::vec4 color) { Box(min, max, radius, color, color); }
    // A rounded box turned by angle (radians) around its centre: leaves, rays, stems.
    void RotatedBox(glm::vec2 centre, glm::vec2 half, float radius, float angle, glm::vec4 top, glm::vec4 bottom);
    void RotatedBox(glm::vec2 centre, glm::vec2 half, float radius, float angle, glm::vec4 color) { RotatedBox(centre, half, radius, angle, color, color); }
    void Circle(glm::vec2 centre, float r, glm::vec4 top, glm::vec4 bottom) { Box(centre - r, centre + r, r, top, bottom); }
    void Circle(glm::vec2 centre, float r, glm::vec4 color) { Box(centre - r, centre + r, r, color, color); }
    // A soft shadow under a box: blur is in pixels.
    void Shadow(glm::vec2 min, glm::vec2 max, float radius, float blur, glm::vec4 color);
    // A filled triangle with smooth edges; the edge a-b is left hard (where it joins a box).
    void Triangle(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec4 color, bool smoothAB = true);

    // Only draw inside a rectangle until PopClip.
    void PushClip(glm::vec2 min, glm::vec2 max);
    void PopClip();
    int Width() const { return width; }
    int Height() const { return height; }

private:
    struct Vertex { glm::vec2 pos, uv; glm::vec4 color, shape; glm::vec3 local; };
    std::vector<Vertex> vertices;
    std::unique_ptr<Shader> shader;
    unsigned vao = 0, vbo = 0, atlas = 0;
    int width = 0, height = 0;
    float bakedScale = 0;
    Font fonts[int(FontId::Count)];
    struct Face;
    std::vector<std::unique_ptr<Face>> faces;
    std::vector<glm::ivec4> clips;
    void Bake(float scale);
    void Flush();
    void ApplyClip();
    float Kern(const Font& font, unsigned a, unsigned b) const;
};

} // namespace ui
