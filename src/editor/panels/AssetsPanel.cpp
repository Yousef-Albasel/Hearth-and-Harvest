#include "editor/Panels.h"
#include <filesystem>
#include <algorithm>
#include <cctype>

namespace {
class AssetsPanel final : public EditorPanel {
public:
    AssetsPanel() : EditorPanel("Assets") { Refresh(); }
    void Draw(EditorContext& c) override {
        if (ImGui::Begin(Title(), &visible)) {
            const char* categories[] = {"Models", "Animations", "Shaders", "Textures"};
            for (int i = 0; i < 4; ++i) {
                if (i) ImGui::SameLine();
                if (ImGui::Selectable(categories[i], category == i, 0, ImVec2(90, 0))) category = i;
            }
            ImGui::SameLine(); if (ImGui::SmallButton("Refresh")) Refresh();
            filter.Draw("Filter", 200);
            if (!error.empty()) ImGui::TextWrapped("%s", error.c_str());
            ImGui::TextDisabled("Double-click a character model to load it, or a loaded clip to preview it.");
            if (ImGui::BeginTable("Files", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV)) {
                ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 230);
                ImGui::TableSetupColumn("Location");
                for (const auto& file : files) {
                    if (file.category != category || !filter.PassFilter(file.path.c_str())) continue;
                    ImGui::TableNextRow(); ImGui::TableNextColumn();
                    ImGui::PushID(file.path.c_str());
                    if (ImGui::Selectable(file.name.c_str(), selectedPath == file.path,
                        ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
                        selectedPath = file.path;
                        if (ImGui::IsMouseDoubleClicked(0)) {
                            if (file.model >= 0) {
                                c.scene.LoadNPCModel(static_cast<ModelType>(file.model)); c.state.selection = SceneObject::NPC;
                            } else if (category == 1 && c.scene.ActiveNPC().GetModel() && c.scene.ActiveNPC().GetModel()->HasAnimation(file.clip)) {
                                c.scene.PreviewAnimation(file.clip); c.state.selection = SceneObject::NPC;
                            } else c.scene.Log("Asset: " + file.path);
                        }
                    }
                    if (ImGui::BeginPopupContextItem()) {
                        if (ImGui::MenuItem("Copy path")) ImGui::SetClipboardText(file.path.c_str());
                        ImGui::EndPopup();
                    }
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(file.path.c_str());
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
        }
        ImGui::End();
    }
private:
    struct Asset { std::string name, path, clip; int category = 0, model = -1; };
    std::vector<Asset> files;
    int category = 0;
    ImGuiTextFilter filter;
    std::string selectedPath, error;
    void Refresh() {
        files.clear(); error.clear();
        const auto animations = DiscoverCharacterAnimations(GetModelPath(ModelType::Peasant1));
        for (const auto& root : {"../assets", "../src/res/shaders"}) {
            std::error_code ec;
            std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, ec), end;
            while (!ec && it != end) {
                if (it->is_regular_file(ec)) {
                    Asset file; file.path = it->path().generic_string(); file.name = it->path().filename().string();
                    auto extension = it->path().extension().string();
                    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
                    int category = -1;
                    if (extension == ".fbx" || extension == ".glb" || extension == ".obj") category = 0;
                    if (extension == ".shader") category = 2;
                    if (extension == ".png" || extension == ".jpg" || extension == ".jpeg") category = 3;
                    if (extension == ".fbx") {
                        file.clip = it->path().stem().string();
                        if (animations.count(file.clip)) category = 1;
                        for (int i = 0; i < static_cast<int>(ModelType::COUNT); ++i)
                            if (it->path().lexically_normal() == std::filesystem::path(GetModelPath(static_cast<ModelType>(i))).lexically_normal()) file.model = i;
                    }
                    if (category >= 0) { file.category = category; files.push_back(std::move(file)); }
                }
                it.increment(ec);
            }
            if (ec) error = "Asset scan: " + ec.message();
        }
        std::sort(files.begin(), files.end(), [](const Asset& a, const Asset& b) { return a.path < b.path; });
    }
};
}
std::unique_ptr<EditorPanel> MakeAssetsPanel() { return std::make_unique<AssetsPanel>(); }
