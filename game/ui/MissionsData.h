#pragma once
#include "game/ObjectiveManager.h"
#include <string>
#include <vector>

namespace icarus::ui {
struct MissionObjectiveData {
    uint32_t missionId=0,id=0;
    std::string title,description;
    uint8_t category=0,state=0;
    bool optional=false;
};
struct MissionData {
    uint32_t id=0,index=0,contentState=0;
    std::string title,description;
    uint8_t category=0,state=0;
    std::vector<MissionObjectiveData> objectives;
};
struct MissionsData {
    bool hasCompleted=false;
    std::vector<MissionData> missions;
};

inline ObjectiveState missionScreenState(const Objective& objective){
    for(auto state:{ObjectiveState::kInProgress,ObjectiveState::kCancelled,ObjectiveState::kCompleted,ObjectiveState::kFailed})
        if(objective.isInState(state))return state;
    return ObjectiveState::kNotAssigned;
}

// Copies only assigned, live data. The caller owns the result and can safely
// expose it to the movie runtime without retaining ObjectiveManager pointers.
inline bool collectMissionsData(const ObjectiveManager& manager,MissionsData& output,std::string& error){
    error.clear();try{
        MissionsData next;size_t bytes=0,objectives=0;
        for(auto* mission:manager.m_missions){
            if(!mission)continue;
            next.hasCompleted|=mission->m_state==ObjectiveState::kCompleted;
            if(!mission->m_dtpMission||mission->m_state==ObjectiveState::kNotAssigned||mission->m_state==ObjectiveState::kDeleted)continue;
            if(next.missions.size()>=10000){error="mission screen count budget";return false;}
            MissionData row;row.id=mission->m_dtpIndex;row.index=mission->getMissionIndex();row.title=mission->getName();row.description=mission->getDescription();
            row.category=mission->isMainMission()?1:2;row.contentState=mission->m_dword18;row.state=mission->m_active?6:uint8_t(mission->m_state);
            bytes+=row.title.size()+row.description.size();if(bytes>8000000){error="mission screen string budget";return false;}
            auto append=[&](const std::list<Objective*>& items,uint8_t category){for(auto* objective:items){if(!objective)continue;const auto state=missionScreenState(*objective);if(state==ObjectiveState::kNotAssigned||state==ObjectiveState::kDeleted)continue;if(++objectives>100000){error="objective screen count budget";return false;}MissionObjectiveData item;item.missionId=row.id;item.id=objective->getDtpIndex();item.title=objective->getName();item.description=objective->getDescription();item.category=category;item.state=uint8_t(state);item.optional=false;bytes+=item.title.size()+item.description.size();if(bytes>8000000){error="mission screen string budget";return false;}row.objectives.push_back(std::move(item));}return true;};
            if(!append(mission->m_primaryObjectives,1)||!append(mission->m_secondaryObjectives,2))return false;
            next.missions.push_back(std::move(row));
        }
        output=std::move(next);return true;
    }catch(const std::exception& exception){error=exception.what();return false;}
}
}
