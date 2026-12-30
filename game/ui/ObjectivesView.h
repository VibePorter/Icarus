#pragma once
#include "game/ObjectiveManager.h"
#include <vector>
namespace icarus::ui {
// Rebuilt from live state. The view retains only a stable data ID across frames and unloads.
inline bool listedObjectiveState(ObjectiveState state){return state==ObjectiveState::kInProgress||state==ObjectiveState::kCompleted||state==ObjectiveState::kFailed||state==ObjectiveState::kCancelled;}
inline std::vector<Mission*> listedMissions(const ObjectiveManager& manager,bool history){
    std::vector<Mission*> rows;
    for(auto* mission:manager.m_missions)if(mission&&listedObjectiveState(mission->m_state)&&((mission->m_state!=ObjectiveState::kInProgress)==history))rows.push_back(mission);
    return rows;
}
class ObjectivesView {
    uint32_t selected=0;
    bool history=false;
public:
    void reset(){selected=0;history=false;}
    bool draw(const ObjectiveManager&); // true requests close
};
}
