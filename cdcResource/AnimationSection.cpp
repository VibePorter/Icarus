#include <cstdio>
#include <cstring>
#include "AnimationSection.h"
#include "cdcAnim/AnimConvert.h"
#include "cdcKit/Animation/anitracker.h"

namespace cdc {

uint32_t AnimationSection::StartResource(uint32_t sectionId, uint32_t unknown6, uint32_t size, bool& alreadyLoaded) {
	alreadyLoaded = ANITRACKER_ResolveAnimation(sectionId, size) == nullptr;
	return ANITRACKER_FindAnimation(sectionId); // if ResolveAnimation returned the index this wouldn't be needed
}

void AnimationSection::ReleaseResource(uint32_t id) {
	ANITRACKER_FreeAnimation(id);
}

void AnimationSection::HandleResourceData(uint32_t handle, void *src, uint32_t size, uint32_t offset) {
	auto& animation = aniTracker[handle];
	if (!animation.payload || offset > animation.size || size > animation.size - offset) {
		fprintf(stderr, "Animation %x: ignoring data outside its size\n", handle);
		return;
	}
	memcpy(animation.payload + offset, src, size);
}

#ifdef ICARUS_NATIVE_RESOURCES
bool AnimationSection::constructResolved(uint32_t handle, const SectionRecord& record, uint32_t section) {
	if (!convertAnimFragment(record, section, *aniTracker[handle].animationData)) {
		fprintf(stderr, "Animation %x: malformed\n", handle);
		return false;
	}
	return true;
}
#endif

void *AnimationSection::GetBasePointer(uint32_t handle) {
	return (void*)aniTracker[handle].animationData;
}

void *AnimationSection::GetResolveBasePointer(uint32_t handle) {
	return aniTracker[handle].payload;
}

uint32_t AnimationSection::FindResource(uint32_t sectionId) {
	return ANITRACKER_FindAnimation(sectionId);
}

}
