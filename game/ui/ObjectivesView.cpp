#include "ObjectivesView.h"
#include "imgui/imgui.h"
#include <algorithm>
namespace icarus::ui {
bool ObjectivesView::draw(const ObjectiveManager& manager){
    const auto* viewport=ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);ImGui::SetNextWindowSize(viewport->Size);
    ImGui::PushStyleColor(ImGuiCol_WindowBg,ImVec4(.035f,.033f,.025f,.97f));
    ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(.94f,.82f,.57f,1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(32,28));
    bool close=false;
    ImGui::Begin("Mission journal",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextUnformatted("OBJECTIVES");ImGui::SameLine();
    if(ImGui::Button("Close [Esc]"))close=true;
    ImGui::Separator();
    if(ImGui::Selectable("Current missions",!history,0,ImVec2(180,28))){history=false;selected=0;}
    ImGui::SameLine();if(ImGui::Selectable("Finished missions",history,0,ImVec2(180,28))){history=true;selected=0;}
    auto rows=listedMissions(manager,history);
    Mission* detail=nullptr;for(auto* row:rows)if(row->m_dtpIndex==selected)detail=row;
    if(!detail&&!rows.empty()){detail=rows.front();selected=detail->m_dtpIndex;}
    if(rows.empty()){selected=0;ImGui::Spacing();ImGui::TextUnformatted(history?"No finished missions.":"No current missions.");}
    else {
        ImGui::BeginChild("missions",ImVec2(std::max(180.f,viewport->Size.x*.32f),0),true);
        for(auto* row:rows){ImGui::PushID(int(row->m_dtpIndex));if(ImGui::Selectable(row->getName(),row==detail)){selected=row->m_dtpIndex;detail=row;}ImGui::PopID();}
        ImGui::EndChild();ImGui::SameLine();ImGui::BeginChild("details",ImVec2(0,0),true);
        if(detail){
            ImGui::PushTextWrapPos(0);ImGui::TextUnformatted(detail->getName());ImGui::TextUnformatted(detail->getState());ImGui::Separator();ImGui::TextUnformatted(detail->getDescription());
            auto objectives=[&](const auto& items,const char* label){
                bool heading=false;
                for(auto* objective:items){if(!objective||objective->isInState(ObjectiveState::kNotAssigned)||objective->isInState(ObjectiveState::kDeleted))continue;
                    if(!heading){ImGui::Spacing();ImGui::Separator();ImGui::TextUnformatted(label);heading=true;}
                    ImGui::Spacing();ImGui::TextUnformatted(objective->getName());ImGui::TextUnformatted(objective->getState());ImGui::TextUnformatted(objective->getDescription());
                }
            };
            objectives(detail->m_primaryObjectives,"PRIMARY OBJECTIVES");objectives(detail->m_secondaryObjectives,"SECONDARY OBJECTIVES");ImGui::PopTextWrapPos();
        }
        ImGui::EndChild();
    }
    ImGui::End();ImGui::PopStyleVar();ImGui::PopStyleColor(2);return close;
}
}
