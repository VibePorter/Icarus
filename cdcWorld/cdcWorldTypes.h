#pragma once
#include <cstdint>
#include "cdcMath/Math.h"

namespace cdc { class RenderMesh; }

// A place on a segment of a model
struct HMarker {
	int32_t segment; // 0, -1 for a place in the world
	uint16_t number; // 4, stands for this marker where a segment is expected
	uint16_t id; // 6
	float position[3]; // 8
	float rotation[3]; // 14
};
static_assert(sizeof(HMarker) == 0x20);

// Common to the collision shapes below
struct HShape {
	uint16_t flags;
	uint8_t rank; // 0 for things, others for parts of characters
	uint8_t id;
};

struct HSphere {
	HShape shape; // 0
	uint16_t word4;
	uint16_t radius; // 6
	int16_t position[3]; // 8
	uint8_t padE[0x12];
	uint8_t byte20; // lets beams through
	uint8_t pad21[3];
};
static_assert(sizeof(HSphere) == 0x24);

struct HBox {
	float size[4]; // 0, from side to side
	float position[4]; // 10
	float rotation[4]; // 20, a quaternion
	HShape shape; // 30
	uint8_t pad34[0xE];
	uint8_t byte42; // lets beams through
	uint8_t pad43[0xD];
};
static_assert(sizeof(HBox) == 0x50);

struct HCapsule { // along z
	float position[4]; // 0
	float rotation[4]; // 10
	HShape shape; // 20
	uint16_t word24;
	uint16_t radius; // 26
	uint16_t length; // 28, without the caps
	uint8_t pad2A[0xC];
	uint8_t byte36; // lets beams through
	uint8_t pad37[9];
};
static_assert(sizeof(HCapsule) == 0x40);

struct HHull { // convex
	float position[4]; // 0
	float rotation[4]; // 10
	uint8_t pad20[0x34];
	HShape shape; // 54
	uint8_t pad58[0xE];
	uint8_t byte66; // lets beams through
	uint8_t pad67;
	uint32_t geometry; // 68, a serialized pointer. See CollisionData.h
	uint32_t runtimeGeometry; // 6C
};
static_assert(sizeof(HHull) == 0x70);

// What belongs to a segment. Only its arrays are pointers.
struct HInfo {
	uint32_t numSpheres; // 0
	HSphere *spheres;
	uint32_t numBoxes; // 8
	HBox *boxes;
	uint32_t numMarkers; // 10
	HMarker *markers; // 14
	uint32_t numCapsules; // 18
	HCapsule *capsules;
	uint32_t numHulls; // 20
	HHull *hulls;
};

// On x86 these overlay serialized data. Native builds convert them in
// ObjectSection.cpp. Offsets are the serialized ones.
struct Segment {
	uint32_t pad0[8];
	cdc::Vector pivot; // 20
	uint32_t flags; // 30
	uint32_t pad34;
	uint32_t parent; // 38
	HInfo *hInfo;
};

#ifndef ICARUS_NATIVE_RESOURCES
static_assert(sizeof(Segment) == 0x40 && sizeof(HInfo) == 0x28);
#endif

struct SegmentList { // line 507
	int32_t numSegments; // 0
	Segment *segmentList; // 4
};

namespace dtp {

struct BoneMapEntry {
	uint16_t boneID;
	uint16_t boneIndex;
};

struct BoneMap { // not to be confused with cdc::BoneMap
	uint32_t count;
	uint32_t pad;
	BoneMapEntry *entries;
};

struct Model { // line 516
	// TODO: the void* targets are unknown, so the native build can't convert them
#ifndef ICARUS_NATIVE_RESOURCES
	void *field_0;
#endif
	uint32_t oldNumSegments; // 4
	uint32_t numVirtSegments; // 8
	Segment *oldSegmentList; // C
#ifndef ICARUS_NATIVE_RESOURCES
	void *field_10;
	void *field_14;
	void *field_18;
#endif
	int field_1C;
	int field_20;
	int field_24;
	int field_28;
#ifndef ICARUS_NATIVE_RESOURCES
	void *field_2C;
#endif
	int field_30;
	int field_34;
	int field_38;
	int field_3C;
	int field_40;
#ifndef ICARUS_NATIVE_RESOURCES
	void *field_44;
	void *field_48;
	void *field_4C;
	void *field_50;
#endif
	int field_54;
	int field_58;
	int field_5C;
	int field_60;
	cdc::RenderMesh *renderMesh; // 64
	SegmentList *segList; // 68
	BoneMap *boneMap; // 6C
	uint32_t boneMapHash; // 70

	inline uint32_t GetNumSegments() {
		if (segList)
			return segList->numSegments;
		else
			return oldNumSegments;
	}
	inline Segment *GetSegmentList() {
		if (segList)
			return segList->segmentList;
		else
			return oldSegmentList;
	}
	inline int16_t GetBoneIndexFromID(uint16_t boneID) {
		if (oldNumSegments == 1)
			return 0;
		// assert (boneMap);
		for (uint32_t i=0; i<boneMap->count; i++) {
			if (boneID == boneMap->entries[i].boneID)
				return boneMap->entries[i].boneIndex;
		}
		return -1;
	}
};

#ifndef ICARUS_NATIVE_RESOURCES
static_assert(sizeof(Model) == 0x74);
#endif

}
