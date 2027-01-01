#pragma once
#include <cstdint>

namespace cdc {

class ObjectBlobAnim;

}

namespace dtp {

struct AnimEntry;
struct AnimGraphRootRef;
struct AnimStateGraph;
struct NpcMovement;
struct AnimLibrary;
struct AnimRandomSet;
struct AnimDelays;
struct AnimIdle;
struct Model;
struct SoundPlex;

// Offsets are the serialized ones. Native builds convert the block, see ObjectSection.cpp.
struct ObjectBaseData {

	struct SoundHandle {
		dtp::SoundPlex* m_plex;
		uint16_t word4;
		uint16_t word6;
		uint32_t dword8;
	};

	uint32_t dword0;
		// 00001000 invisible (triggers, etc.), see Instance::IntroduceInstance
		// 00002000 no_dump, see cdc::ObjectManager::ReleaseObject
		// 00080000 has no visible model (effects, volumes, etc.), see InstanceDrawable::draw
		// 20000000 see MeshComponent::SetModel
	uint32_t dword4;
		// 00000100 is sky
		// 00004000 has bones
	uint32_t dword8;
	uint32_t dwordC;
	float float10_lod1_distance_maybe;
	float float14_lod2_distance_maybe;
	uint8_t byte18_lod1_rmi_selector_maybe;
	uint8_t byte19_lod2_rmi_selector_maybe;
	uint8_t f1A[6];
	float float20;
	uint16_t word24;
	uint8_t byte26;
	uint8_t f27;
	float fl28;
#ifdef ICARUS_NATIVE_RESOURCES
	uint8_t f2C[4]; // see resistances
#else
	const float *resistances; // 2C, factors for damage, see HealthData::Resistance
#endif
	uint16_t word30;
	uint8_t f32[6];
	uint32_t numAnims; // 38
	dtp::AnimEntry *animations; // 3C
	uint16_t word40;
	uint16_t word42;
	uint32_t dword44;
	uint32_t hasAnimGraph; // 48
	dtp::AnimGraphRootRef *pAnimGraph; // 4C
	uint32_t numHostedAnimGraphs;
	dtp::AnimGraphRootRef *pHostedAnimGraphs;
	uint32_t dword58;
	uint32_t dword5C;
	uint32_t dword60;
	int field_64_IK;
	uint8_t gap68[4];
	int field_6C;
	uint8_t gap70[8];
	int field_78_cloth;
	int field_7C_softBody;
	uint32_t dword80;
	uint32_t numSounds;
	SoundHandle *sounds;
	uint32_t dword8C;
	uint32_t dword90;
	uint32_t dword94_softAccessory;
	uint32_t dword98;
	uint32_t dword9C;
	uint32_t dwordA0;
	uint32_t dwordA4;
	uint32_t dwordA8;
	uint32_t dwordAC;
	uint32_t dwordB0;
	uint32_t dwordB4;
	uint32_t dwordB8;
	void *TuneDataPtr; // BC, override data in object by this
	uint32_t m_scriptTypeID; // C0
#ifndef ICARUS_NATIVE_RESOURCES
	cdc::ObjectBlobAnim **animationsC4; // TODO: element count unknown, so the native build can't convert it
#endif
	uint32_t dwordC8;
	uint32_t dwordCC;
	uint32_t dwordD0;
	uint32_t dwordD4;
	uint32_t dwordD8;
	uint32_t dwordDC;
	uint32_t dwordE0;
	uint32_t dwordE4;
	uint32_t dwordE8;
	uint32_t dwordEC;
	uint32_t dwordF0;
	uint32_t dwordF4;
	uint32_t dwordF8;
	uint16_t numModels; // FC
	uint8_t fFE[2];
	dtp::Model **models;
	uint32_t dword104;
	uint32_t dword108;
	uint32_t dword10C;
	uint32_t dword110;
	uint32_t dword114;
	uint16_t baseObject_objectListIndex;
	uint16_t dword11A;
	uint32_t dword11C;
	uint32_t dword120;
	uint32_t dword124;
	uint32_t dword128;
	uint32_t hasDeferredLightMaybe;
	uint32_t dword130;
	uint32_t dword134;
	uint32_t dword138;
	uint8_t isHighlighted; // 13C, when it can be used. Sections can have their own
	uint8_t highlightFromAnyAngle; // 13D
	uint16_t word13E;
	// TODO: 140 and 144 are groups of parts that do not shine
#ifdef ICARUS_NATIVE_RESOURCES
	const dtp::NpcMovement *movement; // converted from TuneDataPtr, null if that is none
	const dtp::AnimLibrary *animationLibrary; // at +0xC4, null without
	const dtp::AnimRandomSet *randomSets; // at +0xD8, dwordD4 of them. Null without
	const dtp::AnimDelays *animDelays; // converted from TuneDataPtr, null without
	const dtp::AnimIdle *animIdle; // like this
	const float *resistances; // at +0x2C, factors for damage, see HealthData::Resistance. Null without
#endif
};

#ifndef ICARUS_NATIVE_RESOURCES
static_assert(sizeof(ObjectBaseData) == 0x140);
#endif

}
