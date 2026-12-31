#pragma once
#include <cstdint>
#include <map>

namespace cdc { class ScriptManager; }

// For checkpoints: what scripts have set, by the id of the instance
struct TriggerVolumeFlags { bool visible, forPlayer, forOthers, ignoresCloaked; };
std::map<uint32_t, TriggerVolumeFlags> SaveTriggerVolumes();
void RestoreTriggerVolumes(const std::map<uint32_t, TriggerVolumeFlags>& saved);

void RegisterTriggerVolumes(cdc::ScriptManager& manager);
