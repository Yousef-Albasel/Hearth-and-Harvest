#pragma once
#include "EditorContext.h"
#include <memory>

std::unique_ptr<EditorPanel> MakeHierarchyPanel();
std::unique_ptr<EditorPanel> MakeInspectorPanel();
std::unique_ptr<EditorPanel> MakeViewportPanel();
std::unique_ptr<EditorPanel> MakeAnimationPanel();
std::unique_ptr<EditorPanel> MakeAssetsPanel();
std::unique_ptr<EditorPanel> MakeConsolePanel();
void RegisterSceneInspectors(std::vector<EditorObject>& objects);
