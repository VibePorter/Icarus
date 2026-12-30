#pragma once
#include <cstdint>

struct UIActions;

namespace cdc {

struct AnimFragment;

struct AniTracker {
	AnimFragment *animationData; // points to the payload on x86, converted elsewhere
	char *payload;
	uint32_t size; // of the payload
	// uint32_t pad;
};

extern uint32_t gNumLoadedAnimations;
extern AniTracker aniTracker[];

void ANITRACKER_Init();
int ANITRACKER_FindAnimation(uint32_t animID);
// void ANITRACKER_TranslateAnimationList();
uint32_t ANITRACKER_GetRefCount(uint32_t handle);
bool ANITRACKER_IsAnimation(uint32_t handle, uint32_t animID); // whether the handle still is that of this one
void *ANITRACKER_ResolveAnimation(uint32_t id, uint32_t size);
uint32_t ANITRACKER_AllocateAnimation(void *animation, uint32_t size, uint32_t animID);
void ANITRACKER_FreeAnimation(uint32_t handle);

void ANITRACKER_BuildUI(UIActions& uiact);

}
