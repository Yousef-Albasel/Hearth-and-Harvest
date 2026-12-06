#pragma once
#include <glm/glm.hpp>
class Scene;
// Play HUD: clock and purse, interaction hints, the trade panel and the chat box.
// viewProjection: the game camera's, to place speech bubbles over villagers' heads.
void DrawGameHUD(Scene& scene, const glm::mat4& viewProjection);
