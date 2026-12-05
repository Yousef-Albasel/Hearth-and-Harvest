#pragma once
#include "EditorContext.h"

void DrawMapInspector(EditorContext& context);
// Props (buildings, fences...): catalog picker, list, transform fields and delete.
void DrawPropsInspector(EditorContext& context);
// Click-to-place for the chosen catalog model; returns true while it owns the mouse.
bool DrawPropPlacement(EditorContext& context, const glm::mat4& view, const glm::mat4& projection);
// World-space box around a prop, for click selection. Empty box when the model is missing.
AABB PropBounds(Scene& scene, const world::Prop& prop);
// Draws markers and handles a single click to place/move a label.
// Returns true when map tools consumed the click or are awaiting placement.
bool DrawMapLabels(EditorContext& context, const glm::mat4& view, const glm::mat4& projection);
