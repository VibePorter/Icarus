#pragma once
#include <cstdint>

namespace cdc {

int SND_Init();
uint64_t SND_GetNextDSPClock();
void SND_SystemTimer(float);

}
