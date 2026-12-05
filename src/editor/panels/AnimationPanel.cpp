#include "editor/Panels.h"
#include <algorithm>
#include <cmath>

namespace {
class AnimationPanel final : public EditorPanel {
public:
    AnimationPanel() : EditorPanel("Animation") {}
    void Draw(EditorContext& c) override {
        if (ImGui::Begin(Title(), &visible)) {
            if (c.state.selection != SceneObject::NPC || !c.scene.ActiveNPC().GetModel()) {
                ImGui::TextWrapped("Select a villager to preview its animations.");
            } else {
                auto& npc = c.scene.ActiveNPC();
                auto* model = npc.GetModel();
                auto clips = model->GetAnimationNames();
                if (!model->HasAnimation(selectedClip)) selectedClip = clips.empty() ? "" : clips.front();
                ImGui::SetNextItemWidth(170);
                if (ImGui::BeginCombo("Clip", selectedClip.empty() ? "No clips" : selectedClip.c_str())) {
                    for (const auto& clip : clips) if (ImGui::Selectable(clip.c_str(), clip == selectedClip)) selectedClip = clip;
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
                ImGui::BeginDisabled(selectedClip.empty());
                if (ImGui::Button("Play")) c.scene.PreviewAnimation(selectedClip);
                ImGui::SameLine();
                if (ImGui::Button(npc.IsPreviewPaused() ? "Resume" : "Pause")) npc.SetPreviewPaused(!npc.IsPreviewPaused());
                ImGui::SameLine(); if (ImGui::Button("Stop")) npc.StopPreview();
                ImGui::EndDisabled();
                ImGui::SameLine(); if (ImGui::Button("Reload")) c.scene.ReloadAnimations();
                float speed = npc.GetPreviewSpeed(); bool loop = npc.IsPreviewLooping();
                ImGui::SetNextItemWidth(180);
                if (ImGui::SliderFloat("Speed", &speed, .1f, 2, "%.2fx")) npc.SetPreviewSpeed(speed);
                ImGui::SameLine(); if (ImGui::Checkbox("Loop", &loop)) npc.SetPreviewLooping(loop);
                const float duration = static_cast<float>(model->GetAnimationDuration(npc.GetPreviewClip()));
                if (duration > 0) {
                    float time = loop ? std::fmod(npc.GetPreviewTime(), duration) : std::min(npc.GetPreviewTime(), duration);
                    ImGui::SetNextItemWidth(-80);
                    if (ImGui::SliderFloat("Time", &time, 0, duration, "%.2f s")) {
                        npc.SetPreviewTime(time); npc.SetPreviewPaused(true);
                    }
                }
                ImGui::TextDisabled("Preview runs independently while the scene is paused. Scrubbing pauses the clip.");
            }
        }
        ImGui::End();
    }
private:
    std::string selectedClip = "Walking";
};
}
std::unique_ptr<EditorPanel> MakeAnimationPanel() { return std::make_unique<AnimationPanel>(); }
