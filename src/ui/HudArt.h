#pragma once
#include "ui/UiPainter.h"

// The HUD's drawn ornaments, all from rounded boxes (no image files): framed walnut panels,
// laurel sprigs, and small icons. s is the HUD scale, alpha fades the whole piece.
namespace ui::art {

glm::vec4 Rgb(int r, int g, int b, float a = 1);

// A walnut panel: dark rim, brass edge, a fine inner gold line with diamond studs at its corners.
void Frame(UiPainter& p, glm::vec2 min, glm::vec2 max, float radius, float s, float alpha = 1);
// A pill with a brass edge (hint bar, name plates); fill is its gradient.
void Plate(UiPainter& p, glm::vec2 min, glm::vec2 max, float s, glm::vec4 top, glm::vec4 bottom, float alpha = 1);
// A laurel sprig growing from base in direction angle (radians); bend > 0 curls it clockwise.
void Sprig(UiPainter& p, glm::vec2 base, float angle, float length, float bend, float s, glm::vec4 light, glm::vec4 dark, float alpha = 1);
void Diamond(UiPainter& p, glm::vec2 centre, float r, glm::vec4 color);
void Divider(UiPainter& p, float x0, float x1, float y, float s, float alpha = 1);

// Icons, size is their height in pixels.
void Coin(UiPainter& p, glm::vec2 centre, float size, float alpha = 1);
void Sun(UiPainter& p, glm::vec2 centre, float size, float alpha = 1);
void Moon(UiPainter& p, glm::vec2 centre, float size, glm::vec4 background, float alpha = 1);
void Wheat(UiPainter& p, glm::vec2 centre, float size, float alpha = 1, glm::vec4 light = Rgb(246, 196, 82), glm::vec4 dark = Rgb(196, 130, 40));
void SeedBag(UiPainter& p, glm::vec2 centre, float size, float alpha = 1);
// A striped market awning, scalloped along its bottom edge.
void Awning(UiPainter& p, glm::vec2 min, glm::vec2 max, float s, float alpha = 1);

} // namespace ui::art
