#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

// The lights that effects switched on for some seconds. Knows only numbers. From 0x718570 and 0x718980
class LightList {
public:
	static constexpr size_t most = 10; // the oldest one goes for an eleventh
	struct Light { uint32_t owner, data; float start, milliseconds; }; // instance, EffectLight

	void Start(uint32_t owner, uint32_t data, float seconds, float now) {
		if (lights.size() >= most)
			lights.erase(lights.begin());
		lights.push_back({owner, data, now, seconds * 1000.f});
	}
	template<class Gone> void Update(float now, Gone isGone) {
		std::erase_if(lights, [&](const Light& l) { return !(now - l.start <= l.milliseconds) || isGone(l.owner); });
	}
	void Clear() { lights.clear(); }
	const std::vector<Light>& All() const { return lights; }

private:
	std::vector<Light> lights;
};
