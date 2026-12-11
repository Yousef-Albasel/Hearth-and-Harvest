#include "MapTools.h"
#include "EditorMath.h"
#include "EditorWidgets.h"
#include <algorithm>
#include <cstdio>

namespace {
void SelectLabel(EditorState& state, const world::MapLabel& label) {
    state.selection=SceneObject::Map; state.selectedLabel=label.id;
    std::snprintf(state.labelName,sizeof(state.labelName),"%s",label.name.c_str());
    state.placingLabel=false; state.movingLabel.clear(); state.tileBrush=TileBrush::Off;
}
}

void DrawMapInspector(EditorContext& c) {
    auto& s=c.state;
    if(EditorWidgets::Section("Map labels")) {
        ImGui::Checkbox("Show labels",&s.showLabels);
        ImGui::BeginChild("Label list",{0,110},true);
        for(const auto& label:c.scene.labels) {
            ImGui::PushID(label.id.c_str());
            if(ImGui::Selectable(label.name.c_str(),s.selectedLabel==label.id)) SelectLabel(s,label);
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::InputText("Name",s.labelName,sizeof(s.labelName));
        const bool validName=world::ValidLabelContent(s.labelName,{0,0,0},c.scene.farm.GetWorldSize()*.5f);
        if(!validName) ImGui::TextWrapped("Enter a name, up to 128 UTF-8 bytes, without control characters.");
        ImGui::BeginDisabled(!validName || c.scene.labels.size()>=4096);
        if(ImGui::Button("Place new label")) {
            s.placingLabel=true; s.movingLabel.clear(); s.selectedLabel.clear();
            s.tileBrush=TileBrush::Off; s.running=false; s.step=false; s.showLabels=true;
        }
        ImGui::EndDisabled();
        if(const auto* label=c.scene.FindLabel(s.selectedLabel)) {
            // Copy before a mutation can invalidate a vector element.
            const auto value=*label;
            ImGui::TextWrapped("ID: %s",value.id.c_str());
            ImGui::BeginDisabled(!validName);
            if(ImGui::Button("Rename")) c.scene.UpdateLabel(value.id,s.labelName,value.center);
            ImGui::EndDisabled();
            glm::vec2 center(value.center.x,value.center.z);
            const float half=c.scene.farm.GetWorldSize()*.5f;
            if(ImGui::DragFloat2("Center X/Z",&center.x,.1f,-half,half,"%.2f",ImGuiSliderFlags_AlwaysClamp))
                c.scene.UpdateLabel(value.id,value.name,{center.x,0,center.y});
            if(ImGui::Button("Move with mouse")) {
                s.placingLabel=true; s.movingLabel=value.id; s.tileBrush=TileBrush::Off;
                s.running=false; s.step=false;
            }
            ImGui::SameLine();
            if(ImGui::Button("Delete")) {
                c.scene.RemoveLabel(value.id); s.selectedLabel.clear(); s.placingLabel=false; s.movingLabel.clear();
            }
        }
        if(s.placingLabel) {
            ImGui::TextWrapped("Click ground in Scene View to set the center. Escape cancels.");
            if(ImGui::Button("Cancel placement")) { s.placingLabel=false; s.movingLabel.clear(); }
        }
    }
    if(EditorWidgets::Section("Navigation tiles")) {
        const char* names[]={"Blocked","Unblock to grass","Traversal cost"};
        const TileBrush brushes[]={TileBrush::Block,TileBrush::Unblock,TileBrush::Cost};
        for(int i=0;i<3;++i) if(ImGui::RadioButton(names[i],s.tileBrush==brushes[i])) {
            s.tileBrush=brushes[i]; s.placingLabel=false; s.running=false; s.step=false;
        }
        ImGui::DragFloat("Cost",&s.brushCost,.05f,.1f,1000,"%.2f",ImGuiSliderFlags_AlwaysClamp);
        if(ImGui::Button("Stop painting")) s.tileBrush=TileBrush::Off;
        ImGui::TextWrapped("Click / drag tiles in Scene View. Blocked removes soil/crops and prevents walking. Unblock restores grass. Cost 1 is grass; village paths are 0.5 and farm soil counts 1.5x, so NPCs prefer paths. Buildings, fences, tree trunks, benches, rocks, barrels and bushes block their tiles automatically.");
        ImGui::TextWrapped("Save labels and tile settings with Scene > Save World.");
    }
}

bool DrawMapLabels(EditorContext& c,const glm::mat4& view,const glm::mat4& projection) {
    auto& s=c.state;
    const bool placing=s.selection==SceneObject::Map && s.placingLabel;
    const bool canClick=s.viewportHovered && !s.captureMouse && !ImGui::IsMouseDown(1) && ImGui::IsMouseClicked(0);
    bool selected=false;
    if(s.showLabels) {
        auto* draw=ImGui::GetWindowDrawList();
        draw->PushClipRect(s.viewportOrigin,{s.viewportOrigin.x+s.viewportSize.x,s.viewportOrigin.y+s.viewportSize.y},true);
        for(const auto& label:c.scene.labels) {
            const auto clip=projection*view*glm::vec4(label.center+glm::vec3(0,.06f,0),1);
            if(clip.w<=0 || clip.z < -clip.w || clip.z > clip.w) continue;
            const ImVec2 p{s.viewportOrigin.x+(clip.x/clip.w+1)*.5f*s.viewportSize.x,
                s.viewportOrigin.y+(1-clip.y/clip.w)*.5f*s.viewportSize.y};
            const auto textSize=ImGui::CalcTextSize(label.name.c_str());
            const ImVec2 lo{p.x+9,p.y-textSize.y-8}, hi{lo.x+textSize.x+10,p.y-2};
            const bool active=s.selectedLabel==label.id;
            draw->AddCircleFilled(p,5,active ? IM_COL32(255,215,100,255) : IM_COL32(180,220,255,255));
            draw->AddRectFilled(lo,hi,IM_COL32(20,27,32,230),3);
            draw->AddText({lo.x+5,lo.y+3},IM_COL32(245,245,235,255),label.name.c_str());
            const auto mouse=ImGui::GetIO().MousePos;
            if(canClick && !placing && s.tileBrush==TileBrush::Off && mouse.x>=lo.x && mouse.x<=hi.x && mouse.y>=lo.y && mouse.y<=hi.y) {
                SelectLabel(s,label); selected=true;
            }
        }
        draw->PopClipRect();
    }
    if(placing && canClick) {
        const auto mouse=ImGui::GetIO().MousePos;
        const auto ray=EditorMath::ViewRay({(mouse.x-s.viewportOrigin.x)/s.viewportSize.x,
            (mouse.y-s.viewportOrigin.y)/s.viewportSize.y},view,projection);
        const auto origin=s.camera.getCameraPos();
        const float distance=std::abs(ray.y)>.0001f ? -origin.y/ray.y : -1;
        auto center=origin+distance*ray; center.y=0;
        if(distance>0 && c.scene.farm.IsInBounds(center.x,center.z)) {
            std::string id=s.movingLabel;
            bool ok=false;
            if(id.empty()) { id=c.scene.AddLabel(s.labelName,center); ok=!id.empty(); }
            else if(const auto* label=c.scene.FindLabel(id)) ok=c.scene.UpdateLabel(id,label->name,center);
            if(ok) SelectLabel(s,*c.scene.FindLabel(id));
            else c.scene.Log("Could not place label: check its name and the label limit.");
        }
    }
    return placing || selected;
}

AABB PropBounds(Scene& scene, const world::Prop& prop) {
    const auto* model=scene.propModels.Get(prop.model);
    if(!model) return AABB(prop.position,prop.position);
    const auto half=scene.propModels.HalfExtents(prop.model,prop.scale);
    const float radius=std::max(half.x,half.y); // ignore yaw: a square that covers any rotation's center area
    const float height=model->GetModelHeight()*prop.scale;
    return AABB(prop.position-glm::vec3(radius,0,radius),prop.position+glm::vec3(radius,height,radius));
}

void DrawPropsInspector(EditorContext& c) {
    auto& s=c.state;
    auto& catalog=c.scene.propCatalog;
    if(EditorWidgets::Section("Place a building or prop")) {
        if(catalog.empty()) ImGui::TextWrapped("No catalog: assets/world/village.json is missing or invalid.");
        else {
            s.propCatalogIndex=std::clamp(s.propCatalogIndex,0,int(catalog.size())-1);
            if(ImGui::BeginCombo("Model",catalog[s.propCatalogIndex].name.c_str())) {
                for(int i=0;i<int(catalog.size());++i)
                    if(ImGui::Selectable(catalog[i].name.c_str(),i==s.propCatalogIndex)) s.propCatalogIndex=i;
                ImGui::EndCombo();
            }
            if(ImGui::Button(s.placingProp ? "Click the ground..." : "Place with mouse")) {
                s.placingProp=true; s.tileBrush=TileBrush::Off; s.placingLabel=false; s.running=false; s.step=false;
            }
            if(s.placingProp) { ImGui::SameLine(); if(ImGui::Button("Cancel")) s.placingProp=false; }
        }
    }
    if(EditorWidgets::Section("Props in the world")) {
        ImGui::Text("%d props",int(c.scene.props.size()));
        static ImGuiTextFilter filter;
        filter.Draw("Filter##props",-1);
        ImGui::BeginChild("Prop list",{0,140},true);
        for(const auto& prop:c.scene.props) {
            const auto slash=prop.model.find_last_of('/');
            const std::string name=(slash==std::string::npos ? prop.model : prop.model.substr(slash+1)) + "##" + prop.id;
            if(!filter.PassFilter(name.c_str())) continue;
            if(ImGui::Selectable(name.c_str(),s.selectedProp==prop.id)) s.selectedProp=prop.id;
        }
        ImGui::EndChild();
        if(const auto* found=c.scene.FindProp(s.selectedProp)) {
            const auto prop=*found; // copy: edits may reallocate the vector
            ImGui::TextWrapped("%s",prop.model.c_str());
            glm::vec2 xz(prop.position.x,prop.position.z);
            float yaw=glm::degrees(prop.yaw), scale=prop.scale;
            bool changed=ImGui::DragFloat2("Position X/Z",&xz.x,.1f);
            changed|=ImGui::SliderFloat("Yaw",&yaw,-180,180,"%.0f deg");
            changed|=ImGui::DragFloat("Scale",&scale,.01f,.001f,1000,"%.3f");
            if(changed) c.scene.UpdateProp(prop.id,{xz.x,0,xz.y},glm::radians(yaw),scale);
            if(ImGui::Button("Delete prop")) { c.scene.RemoveProp(prop.id); s.selectedProp.clear(); }
            ImGui::TextWrapped("Use Move / Rotate in Scene View to drag it. Props are decoration: NPCs walk through them.");
        }
        ImGui::TextWrapped("Click a prop in Scene View to select it. Save with Scene > Save World.");
    }
}

bool DrawPropPlacement(EditorContext& c,const glm::mat4& view,const glm::mat4& projection) {
    auto& s=c.state;
    if(!s.placingProp || c.scene.propCatalog.empty()) return false;
    if(!s.viewportHovered || s.captureMouse || ImGui::IsMouseDown(1) || !ImGui::IsMouseClicked(0)) return true;
    const auto mouse=ImGui::GetIO().MousePos;
    const auto ray=EditorMath::ViewRay({(mouse.x-s.viewportOrigin.x)/s.viewportSize.x,
        (mouse.y-s.viewportOrigin.y)/s.viewportSize.y},view,projection);
    const auto origin=s.camera.getCameraPos();
    const float distance=std::abs(ray.y)>.0001f ? -origin.y/ray.y : -1;
    if(distance<=0) return true;
    const auto& entry=c.scene.propCatalog[std::clamp(s.propCatalogIndex,0,int(c.scene.propCatalog.size())-1)];
    const float scale=c.scene.propModels.ScaleToFit(entry.model,entry.width,entry.height);
    const auto id=c.scene.AddProp(entry.model,origin+distance*ray,0,scale);
    if(id.empty()) c.scene.Log("Could not place " + entry.name + " (outside the map or model missing).");
    else { s.selectedProp=id; s.selection=SceneObject::Props; }
    s.placingProp=false;
    return true;
}
