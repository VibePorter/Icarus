#include <cstddef>
#include <cstring>
#include "SfxMarkerConvert.h"
#include "SoundConvert.h"
#include "cdcResource/SectionBlock.h"

namespace cdc {

using Marker = dtp::sfxmarker;

static constexpr uint32_t markerBytes = 0x3C, triggerBytes = 0x18, actionAt = 0x10;
// Copied as is up to here
static_assert(offsetof(Marker, soundHandles) >= 0x24 && offsetof(Marker, dword20) == 0x20);
static_assert(offsetof(Marker::Trigger, conditionData) == 4 && offsetof(Marker::Trigger, actionData) == actionAt);

static bool convertAction(const SectionRecord& record, const SectionBlock& trigger, uint32_t numSounds, Marker::Trigger& out) {
	const uint32_t action = out.action, word = trigger.raw(actionAt);
	if (action != Marker::EnumAction_Start && action != Marker::EnumAction_End) {
		std::memcpy(&out.actionData.SetVariable, &word, 4);
		return true;
	}
	const uint32_t count = word >> 16;
	uintptr_t refs;
	if (!trigger.pointer(actionAt + 4, refs))
		return false;
	if (count) {
		SectionBlock list;
		if (!list.find(record, refs, count, 4))
			return false;
		for (uint32_t i = 0; i < count; i++)
			if (const uint32_t index = list.raw(i * 4); index <= INT32_MAX && index >= numSounds)
				return false; // negative ones are skipped by the engine
	}
	auto *soundRefs = reinterpret_cast<unsigned int*>(refs);
	if (action == Marker::EnumAction_Start) {
		out.actionData.Start.restartType = static_cast<char>(word);
		out.actionData.Start.numSoundRefs = static_cast<uint16_t>(count);
		out.actionData.Start.soundRefs = soundRefs;
	} else {
		out.actionData.End.endType = static_cast<uint16_t>(word);
		out.actionData.End.numSoundRefs = static_cast<uint16_t>(count);
		out.actionData.End.soundRefs = soundRefs;
	}
	return true;
}

std::unique_ptr<NativeSfxMarker> convertSfxMarker(const SectionRecord& record, uintptr_t address, NativeSounds& sounds) {
	SectionBlock block, table, trigger;
	uintptr_t soundsAt, triggersAt;
	if (!block.find(record, address, 1, markerBytes) || !block.pointer(0x28, soundsAt) || !block.pointer(0x38, triggersAt))
		return nullptr;
	auto native = std::make_unique<NativeSfxMarker>();
	Marker& out = native->marker;
	std::memcpy(static_cast<void*>(&out), block.start, 0x20);
	out.dword20 = block.word(0x20);
	out.numSounds = block.raw(0x2C);
	out.numTriggers = block.raw(0x30);
	// soundHandles is allocated by SFXMARKER_Create. `sounds` has the nodes behind soundData, which are not contiguous here.

	if (out.numSounds) {
		if (!table.find(record, soundsAt, out.numSounds, 4))
			return nullptr;
		native->soundData.resize(out.numSounds);
		for (uint32_t i = 0; i < out.numSounds; i++) {
			uintptr_t value;
			if (!table.pointer(i * 4, value) || !sounds.convert(record, value, native->soundData[i]))
				return nullptr;
		}
		out.soundData = native->soundData.data();
	}

	if (out.numTriggers) {
		if (!trigger.find(record, triggersAt, out.numTriggers, triggerBytes))
			return nullptr;
		native->triggers.resize(out.numTriggers);
		for (uint32_t i = 0; i < out.numTriggers; i++) {
			Marker::Trigger& target = native->triggers[i];
			if (!trigger.find(record, triggersAt + i * triggerBytes, 1, triggerBytes))
				return nullptr;
			std::memcpy(static_cast<void*>(&target), trigger.start, actionAt); // flags and condition
			if (!convertAction(record, trigger, out.numSounds, target))
				return nullptr;
		}
		out.triggers = native->triggers.data();
	}
	return native;
}

}
