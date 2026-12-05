#include "editor/Panels.h"
#include "editor/EditorMath.h"
#include "editor/MapTools.h"
#include "Vendor/ImGuizmo/ImGuizmo.h"
#include <glm/gtc/type_ptr.hpp>
#include <cstdint>
#include <cstdio>

namespace {
class ViewportPanel final : public EditorPanel {
public:
    ViewportPanel() : EditorPanel("Scene View") {}
    void Draw(EditorContext& c) override {
        auto& s = c.state;
        if (ImGui::Begin(Title(), &visible, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            const char* tools[] = {"Select", "Move", "Rotate", "Scale"};
            for (int i = 0; i < 4; ++i) {
                if (i) ImGui::SameLine();
                if (ImGui::RadioButton(tools[i], int(s.tool) == i)) { s.tool = static_cast<TransformTool>(i); s.tileBrush=TileBrush::Off; s.placingLabel=false; }
            }
            ImGui::SameLine(); if (ImGui::Button("Focus")) s.focusSelection = true;
            ImGui::SameLine(); ImGui::Checkbox("Snap", &s.snap);
            if(ImGui::Button("Paint farm")) {
                s.selection=SceneObject::Farm; s.tileBrush=TileBrush::Add; s.running=false; s.step=false; s.placingLabel=false;
            }
            ImGui::SameLine(); if(ImGui::Button("Map labels & navigation")) {
                s.selection=SceneObject::Map; s.tileBrush=TileBrush::Off; s.running=false; s.step=false;
            }
            if(s.selection==SceneObject::Map && s.placingLabel) ImGui::TextDisabled("Click ground to place label | Escape cancels");
            if(s.placingProp) ImGui::TextDisabled("Click ground to place the prop | Escape cancels");
            ImGui::SameLine(); if(ImGui::Button("Props")) { s.selection=SceneObject::Props; s.tileBrush=TileBrush::Off; }
            if(s.selection==SceneObject::Map && s.tileBrush!=TileBrush::Off) {
                if(ImGui::Button("Done")) s.tileBrush=TileBrush::Off;
                ImGui::SameLine(); ImGui::TextDisabled("Click / drag ground | %s",s.tileBrush==TileBrush::Block ? "Block" :
                    s.tileBrush==TileBrush::Unblock ? "Unblock" : "Paint cost");
            }
            if(s.selection==SceneObject::Farm && s.tileBrush!=TileBrush::Off) {
                if(ImGui::RadioButton("Add farmland",s.tileBrush==TileBrush::Add)) s.tileBrush=TileBrush::Add;
                ImGui::SameLine(); if(ImGui::RadioButton("Erase",s.tileBrush==TileBrush::Erase)) s.tileBrush=TileBrush::Erase;
                ImGui::SameLine(); if(ImGui::Button("Done")) s.tileBrush=TileBrush::Off;
                ImGui::SameLine(); ImGui::TextDisabled("Click / drag ground | Shift erases");
            }
            ImGui::TextDisabled("%.0f FPS | %s | RMB + WASD to fly | F focus | 1-4 tools",
                ImGui::GetIO().Framerate, s.running ? "Simulating" : "Paused");
            const auto size = ImGui::GetContentRegionAvail();
            if (size.x >= 1 && size.y >= 1) {
                s.viewportVisible = true;
                s.viewportOrigin = ImGui::GetCursorScreenPos(); s.viewportSize = size;
                auto& target = c.renderer.Viewport();
                auto dpi = ImGui::GetIO().DisplayFramebufferScale;
                target.Resize(int(size.x * dpi.x), int(size.y * dpi.y));
                ImGui::Image(reinterpret_cast<ImTextureID>(static_cast<intptr_t>(target.Texture())), size, {0, 1}, {1, 0});
                s.viewportHovered = ImGui::IsItemHovered();
                s.viewportFocused = ImGui::IsWindowFocused();
                const auto view = s.camera.getViewMatrix();
                const auto projection = c.renderer.Projection(target.Width(), target.Height());
                const bool labels=DrawMapLabels(c,view,projection);
                const bool placingProp=DrawPropPlacement(c,view,projection);
                const bool painting=DrawTileBrush(c,view,projection) || labels || placingProp;
                const bool gizmoCapturesMouse = !painting && DrawGizmo(c, view, projection);
                if (!painting && s.viewportHovered && ImGui::IsMouseClicked(0) && !gizmoCapturesMouse && !s.captureMouse) {
                    const auto mouse = ImGui::GetIO().MousePos;
                    const auto ray = EditorMath::ViewRay({(mouse.x - s.viewportOrigin.x) / size.x,
                        (mouse.y - s.viewportOrigin.y) / size.y}, view, projection);
                    const auto origin = s.camera.getCameraPos();
                    int hit = -1;
                    for (int i = 0; i < int(c.scene.npcs.size()); ++i)
                        if (EditorMath::RayBox(origin, ray, c.scene.npcs[i]->GetAABB())) { hit = i; break; }
                    // Nearest prop under the cursor (props overlap less than their boxes do).
                    std::string propHit; float propDistance = 1e30f;
                    if (hit < 0) for (const auto& prop : c.scene.props) {
                        if (!EditorMath::RayBox(origin, ray, PropBounds(c.scene, prop))) continue;
                        const float d = glm::length(prop.position - origin);
                        if (d < propDistance) { propDistance = d; propHit = prop.id; }
                    }
                    if (hit >= 0) { c.scene.selectedNPC = hit; s.selection = SceneObject::NPC; }
                    else if (!propHit.empty()) { s.selectedProp = propHit; s.selection = SceneObject::Props; }
                    else {
                        const float t = std::abs(ray.y) > .0001f ? -origin.y / ray.y : -1;
                        auto point = origin + ray * t;
                        s.selection = t > 0 && c.scene.farm.IsInBounds(point.x, point.z) ?
                            (c.scene.farm.IsOnFarmPlot(point.x, point.z) ? SceneObject::Farm : SceneObject::Terrain) : SceneObject::None;
                    }
                }
            }
        }
        ImGui::End();
    }
private:
    bool stroke=false, lastTileValid=false, lastErase=false;
    int lastX=0,lastZ=0;
    bool DrawTileBrush(EditorContext& c,const glm::mat4& view,const glm::mat4& projection) {
        auto& s=c.state;
        const bool farmBrush=s.selection==SceneObject::Farm && (s.tileBrush==TileBrush::Add || s.tileBrush==TileBrush::Erase);
        const bool mapBrush=s.selection==SceneObject::Map && s.tileBrush>=TileBrush::Block;
        const bool active=farmBrush || mapBrush;
        if(!active || s.captureMouse || ImGui::IsMouseDown(1) || !ImGui::IsMouseDown(0)) {
            stroke=false; lastTileValid=false;
        }
        if(!active || s.captureMouse || ImGui::IsMouseDown(1)) return active;
        if(!s.viewportHovered) { lastTileValid=false; return true; }
        const auto mouse=ImGui::GetIO().MousePos;
        const auto ray=EditorMath::ViewRay({(mouse.x-s.viewportOrigin.x)/s.viewportSize.x,
            (mouse.y-s.viewportOrigin.y)/s.viewportSize.y},view,projection);
        const auto origin=s.camera.getCameraPos();
        const float distance=std::abs(ray.y)>.0001f ? -origin.y/ray.y : -1;
        const auto point=origin+distance*ray;
        auto& terrain=c.scene.farm.GetTerrain(); int x,z;
        if(distance<=0 || !terrain.WorldToTile(point.x,point.z,x,z)) { lastTileValid=false; return true; }
        const bool erase=farmBrush && (s.tileBrush==TileBrush::Erase || ImGui::GetIO().KeyShift);
        const float size=terrain.GetTileSize(), half=terrain.GetHalfSize();
        ImVec2 corners[4]; bool visible=true;
        const glm::vec2 offsets[]={{0,0},{1,0},{1,1},{0,1}};
        for(int i=0;i<4;++i) {
            const auto clip=projection*view*glm::vec4(-half+(x+offsets[i].x)*size,.025f,-half+(z+offsets[i].y)*size,1);
            if(clip.w<=0) { visible=false; break; }
            corners[i]={s.viewportOrigin.x+(clip.x/clip.w+1)*.5f*s.viewportSize.x,
                s.viewportOrigin.y+(1-clip.y/clip.w)*.5f*s.viewportSize.y};
        }
        if(visible) {
            auto* draw=ImGui::GetWindowDrawList();
            draw->PushClipRect(s.viewportOrigin,{s.viewportOrigin.x+s.viewportSize.x,s.viewportOrigin.y+s.viewportSize.y},true);
            draw->AddConvexPolyFilled(corners,4,erase ? IM_COL32(240,70,60,65) : IM_COL32(110,240,130,65));
            draw->AddPolyline(corners,4,erase ? IM_COL32(255,100,90,255) : IM_COL32(140,255,170,255),ImDrawFlags_Closed,2);
            if(mapBrush) {
                const auto* tile=terrain.GetTile(x,z);
                char text[96]; std::snprintf(text,sizeof(text),"Tile %d, %d | %s | Cost %.1f",x,z,
                    tile->IsWalkable() ? "Walkable" : "Blocked",tile->traversalCost);
                const ImVec2 at{mouse.x+16,mouse.y+16};
                const auto size=ImGui::CalcTextSize(text);
                draw->AddRectFilled(at,{at.x+size.x+8,at.y+size.y+6},IM_COL32(20,27,32,240),3);
                draw->AddText({at.x+4,at.y+3},IM_COL32(255,255,255,255),text);
            }
            draw->PopClipRect();
        }
        if(ImGui::IsMouseClicked(0)) { stroke=true; lastTileValid=false; }
        if(stroke && ImGui::IsMouseDown(0)) {
            s.running=false; s.step=false;
            if(!lastTileValid || erase!=lastErase) { lastX=x; lastZ=z; }
            // Fill crossed cells so fast drags don't leave gaps between frames.
            int px=lastX,pz=lastZ,dx=std::abs(x-px),dz=-std::abs(z-pz);
            const int sx=px<x ? 1 : -1, sz=pz<z ? 1 : -1;
            int error=dx+dz;
            for(;;) {
                if(farmBrush) c.scene.PaintFarmTile(px,pz,!erase);
                else if(s.tileBrush==TileBrush::Cost) c.scene.farm.SetTraversalCost(px,pz,s.brushCost);
                else c.scene.SetTileBlocked(px,pz,s.tileBrush==TileBrush::Block);
                if(px==x && pz==z) break;
                const int twice=2*error;
                if(twice>=dz) { error+=dz; px+=sx; }
                if(twice<=dx) { error+=dx; pz+=sz; }
            }
            lastX=x; lastZ=z; lastErase=erase; lastTileValid=true;
        }
        return true;
    }
    bool DrawPropGizmo(EditorContext& c, const glm::mat4& view, const glm::mat4& projection) {
        auto& s = c.state;
        const auto* found = c.scene.FindProp(s.selectedProp);
        if (!found || s.tool == TransformTool::Select || s.captureMouse) return false;
        const auto prop = *found;
        auto matrix = glm::translate(glm::mat4(1), prop.position) * glm::rotate(glm::mat4(1), prop.yaw, glm::vec3(0, 1, 0));
        const auto op = s.tool == TransformTool::Rotate ? ImGuizmo::ROTATE_Y : ImGuizmo::TRANSLATE;
        float snap[3] = {s.snapDistance, s.snapDistance, s.snapDistance};
        if (op == ImGuizmo::ROTATE_Y) snap[0] = 15;
        ImGuizmo::SetDrawlist(); ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetRect(s.viewportOrigin.x, s.viewportOrigin.y, s.viewportSize.x, s.viewportSize.y);
        if (ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(projection), op,
            ImGuizmo::LOCAL, glm::value_ptr(matrix), nullptr, s.snap ? snap : nullptr))
            c.scene.UpdateProp(prop.id, glm::vec3(matrix[3]), std::atan2(matrix[2].x, matrix[2].z), prop.scale);
        return ImGuizmo::IsOver() || ImGuizmo::IsUsing();
    }
    bool DrawGizmo(EditorContext& c, const glm::mat4& view, const glm::mat4& projection) {
        auto& s = c.state;
        const bool npcSelected = s.selection == SceneObject::NPC;
        const bool playerSelected = s.selection == SceneObject::Player;
        if (s.selection == SceneObject::Props) return DrawPropGizmo(c, view, projection);
        if ((!npcSelected && !playerSelected) || s.tool == TransformTool::Select || s.captureMouse) return false;
        auto position = npcSelected ? c.scene.ActiveNPC().GetPosition() : c.scene.player.GetPosition();
        const float yaw = npcSelected ? c.scene.ActiveNPC().GetRotation() : 0;
        const float scale = npcSelected ? c.scene.ActiveNPC().GetScale() : 1;
        auto matrix = glm::translate(glm::mat4(1), position) * glm::rotate(glm::mat4(1), yaw, glm::vec3(0, 1, 0)) *
            glm::scale(glm::mat4(1), glm::vec3(scale));
        auto op = ImGuizmo::TRANSLATE;
        if (npcSelected && s.tool == TransformTool::Rotate) op = ImGuizmo::ROTATE_Y;
        if (npcSelected && s.tool == TransformTool::Scale) op = ImGuizmo::SCALE;
        float snap[3] = {s.snapDistance, s.snapDistance, s.snapDistance};
        if (op == ImGuizmo::ROTATE_Y) snap[0] = 15;
        if (op == ImGuizmo::SCALE) snap[0] = .1f;
        ImGuizmo::SetDrawlist(); ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetRect(s.viewportOrigin.x, s.viewportOrigin.y, s.viewportSize.x, s.viewportSize.y);
        if (ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(projection), op,
            ImGuizmo::LOCAL, glm::value_ptr(matrix), nullptr, s.snap ? snap : nullptr)) {
            if (npcSelected) {
                float newScale = scale;
                for (int axis = 0; axis < 3; ++axis) {
                    const float candidate = glm::length(glm::vec3(matrix[axis]));
                    if (std::abs(candidate - scale) > std::abs(newScale - scale)) newScale = candidate;
                }
                c.scene.ActiveNPC().SetTransform(glm::vec3(matrix[3]), std::atan2(matrix[2].x, matrix[2].z), newScale);
            } else c.scene.player.SetPosition(glm::vec3(matrix[3]));
        }
        return ImGuizmo::IsOver() || ImGuizmo::IsUsing();
    }
};
}
std::unique_ptr<EditorPanel> MakeViewportPanel() { return std::make_unique<ViewportPanel>(); }
