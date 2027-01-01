#pragma once
#include <cstdint>
#include <functional>
#include <vector>
#include "cdcMath/Math.h"
#include "SoundOwner.h"
#include "cdc/dtp/objectbasedata.h"

namespace dtp { struct SoundPlex; }

namespace cdc {

// The sounds of an instance: those in the list of its object, which play once at a time, and others that go with it.
// Retail creates one for any instance (+0x240). Here only the sections of uber objects have them
class SoundComponent : SoundTypes {
public:
	// Where a marker is: 0 for the instance, above for a segment, below for a marker with that id (0x5F0B30)
	using Place = std::function<Vector(int16_t marker)>;

	~SoundComponent();
	SoundComponent() = default;
	SoundComponent(SoundComponent&&) = default;
	SoundComponent& operator=(SoundComponent&&) = delete;

	void Play(dtp::SoundPlex *sound, int16_t marker, bool follows, const Place& place); // 0x605370
	void Start(const dtp::ObjectBaseData::SoundHandle *list, uint32_t count, uint32_t index, const Place& place); // 0x5F1320
	void End(uint32_t index, uint32_t type); // 0x5F0D60, one of the list
	void Update(const Place& place); // those that follow

private:
	struct Playing {
		SoundHandle handle;
		int16_t marker = 0;
		bool isEnding = false;
		bool IsHeard() const { return handle.isSet() && *handle; }
	};
	std::vector<Playing> listed; // by index, as far as they were started
	std::vector<Playing> others;

	static SoundHandle StartAt(dtp::SoundPlex *sound, const Vector& position);
};

}
