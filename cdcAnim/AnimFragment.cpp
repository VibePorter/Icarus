#include <cmath>
#include <cstring>
#include "AnimFragment.h"
#include "cdcWorld/cdcWorldTypes.h"

namespace cdc {

BoneMap *GenerateIDMaps(AnimFragment *fragment, dtp::Model *model) {
	auto *map = new BoneMap;
	memset(map->channelToBoneIndex, 0, sizeof(map->channelToBoneIndex));
	memset(map->bitset, 0, sizeof(map->bitset));
	for (uint32_t i=0; i<fragment->mSegmentCount; i++) {
		uint16_t boneID = fragment->mBoneIDsDataPtr[i];
		int16_t boneIndex = model->GetBoneIndexFromID(boneID);
		map->channelToBoneIndex[i] = boneIndex;
		if (boneIndex != -1)
			map->bitset[boneIndex >> 5] |= 1 << (boneIndex & 31);
	}
	return map;
}

// Reads the first segment only, see AnimFragmentNode::DecompressFrame. The first frame is not where
// the loop begins but one step into it.
float AnimFragment_Speed(const AnimFragment& fragment, dtp::Model *model) {
	const int32_t keys = fragment.mKeyCount;
	if (keys < 2 || fragment.mTimePerKey <= 0 || !fragment.mSegmentCount || !fragment.mBoneIDsDataPtr || !fragment.mSegKeyListPtr ||
		!fragment.mLengthDataPtr || !fragment.mValueDataPtr || model->GetBoneIndexFromID(fragment.mBoneIDsDataPtr[0]) != 0)
		return 0.f;
	const uint32_t mask = fragment.mSegKeyListPtr[1];
	if (mask & 0xF00)
		return 0.f;
	auto *lengths = reinterpret_cast<const char*>(fragment.mLengthDataPtr);
	auto *values = reinterpret_cast<const char*>(fragment.mValueDataPtr + 1);
	float travel[8] {};
	for (uint32_t channel = 0; channel < 8; channel++) {
		if (!(mask & 1 << channel))
			continue;
		uint16_t head[3] {};
		std::memcpy(head, lengths, 2);
		auto value = [&](uint32_t i, bool fixedPoint) {
			if (fixedPoint) {
				int16_t v;
				std::memcpy(&v, values + i * 2, 2);
				return v / 4096.f;
			}
			float v;
			std::memcpy(&v, values + i * 4, 4);
			return v;
		};
		if (head[0] == 0) { // tabulated
			std::memcpy(head, lengths, 4);
			travel[channel] = value(keys - 1, head[1]) - value(0, head[1]);
			values += head[1] ? 2 * ((keys + 1) & ~1) : 4 * keys;
			lengths += 4;
		} else if (head[0] == 1) { // constant
			values += 4;
			lengths += 2;
		} else if (head[0] == 2) { // a start and steps of some keys each
			std::memcpy(head, lengths, 6);
			int32_t left = keys - 1;
			for (uint32_t i = 1; i < head[2] && left > 0; i++) {
				const int32_t length = uint8_t(lengths[5 + i]);
				if (length)
					travel[channel] += value(i, head[1]) * (left < length ? float(left) / length : 1.f);
				left -= length;
			}
			values += head[1] ? 2 * ((head[2] + 1) & ~1) : 4 * head[2];
			lengths += 5 + (head[2] | 1);
		}
	}
	return std::hypot(travel[4], travel[5]) / ((keys - 1) * fragment.mTimePerKey / 3000.f);
}

}
