#include <cstdio>
#include "GlobalData.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcResource/BlockCopy.h"
#include "cdcResource/ResolveObject.h"
#include "cdcResource/ResolveSection.h"
#include "cdcSound/SoundGroups.h"
#include "cdcWorld/Object.h"
#include "postprocessing/ActiveSetConvert.h"

using namespace cdc;

static constexpr uint32_t databaseBytes = 0x5B0, goalBytes = 0x78, playerInfoBytes = 0xE50, upgradeInfoBytes = 0x20, loadingBytes = 0x1C4;
static constexpr uint32_t kEffectsDtp = 0x5A0; // postprocess/effects/dx3_postprocess_v2.ppfx, from globalloading.drm

static_assert(sizeof(UpgradeInitialValue) == 8 && sizeof(PlayerEffect) == 0xC); // borrowed

template<class T>
static std::unique_ptr<T> malformed(const char *part) {
	fprintf(stderr, "Global data: malformed %s\n", part);
	return nullptr;
}

std::unique_ptr<NativeGlobalDatabase> convertGlobalDatabase(const SectionRecord& record, uintptr_t address) {
	auto native = std::make_unique<NativeGlobalDatabase>();
	GlobalDatabase& out = native->data;
	SectionBlock block;
	if (!block.find(record, address, 1, databaseBytes) || !block.string(record, 0x1D0, out.newGameMap))
		return malformed<NativeGlobalDatabase>("GlobalDatabase");
	COPY_WORDS(GlobalDatabase, pad0, pad4, 0x00, 0x08);
	out.numGoals = block.raw(0x08);
	out.numFactions = block.raw(0x10);
	COPY_WORDS(GlobalDatabase, pad18, pad18, 0x18, 0x20);
	out.numFacts = block.raw(0x20);
	COPY_WORDS(GlobalDatabase, pad28, pad28, 0x28, 0x6C);
	out.numLookAtRules = block.raw(0x6C);
	COPY_WORDS(GlobalDatabase, pad74, pad74, 0x74, 0x8C);
	out.numScaleformStrings = block.raw(0x90);
	COPY_WORDS(GlobalDatabase, pad94, pad94, 0x94, 0x1D0);
	COPY_WORDS(GlobalDatabase, pad1d4, pad1d8, 0x1D4, 0x1DC);
	out.numBarksEvents = block.raw(0x1DC);
	COPY_WORDS(GlobalDatabase, pad1e4, lookAtGains, 0x1E4, 0x274);
	out.numLookAtTunings = block.raw(0x274);
	COPY_WORDS(GlobalDatabase, lookAtPlayerNear, pad478, 0x27C, 0x49C);
	out.numBodyPartFactors = block.raw(0x49C);
	COPY_WORDS(GlobalDatabase, headgear4Factor, globalParamInit, 0x4A4, 0x5B0);
	uintptr_t tunings, factors;
	SectionBlock array;
	if (!block.pointer(0x278, tunings) || (out.numLookAtTunings && !array.find(record, tunings, out.numLookAtTunings, sizeof(dtp::LookAtTuning))))
		return malformed<NativeGlobalDatabase>("table of looks");
	out.lookAtTunings = reinterpret_cast<dtp::LookAtTuning*>(tunings);
	if (!block.pointer(0x4A0, factors) || (out.numBodyPartFactors && !array.find(record, factors, out.numBodyPartFactors, sizeof(BodyPartFactor))))
		return malformed<NativeGlobalDatabase>("table of body parts");
	out.bodyPartFactors = reinterpret_cast<BodyPartFactor*>(factors);

	if (!forEach(record, block, 0x0C, out.numGoals, goalBytes, [&](const SectionBlock& block, uint32_t) {
		GoalDesc& out = native->goals.emplace_back();
		COPY_WORDS(GoalDesc, pad4, pad4, 0x04, 0x78);
		return block.string(record, 0x00, out.name);
	}))
		return malformed<NativeGlobalDatabase>("goal");
	if (!forEach(record, block, 0x8C, out.numScaleformStrings, 8, [&](const SectionBlock& block, uint32_t) {
		const char *string;
		if (!block.string(record, 0x00, string) || !string) // ScaleformManager needs all of them
			return false;
		native->scaleformStrings.push_back({const_cast<char*>(string), block.word(0x04)});
		return true;
	}))
		return malformed<NativeGlobalDatabase>("Scaleform string");
	if (!forEach(record, block, 0x1E0, out.numBarksEvents, 4, [&](const SectionBlock& block, uint32_t) {
		return block.string(record, 0x00, native->barkEvents.emplace_back());
	}))
		return malformed<NativeGlobalDatabase>("bark event");
	if (!forEach(record, block, 0x70, out.numLookAtRules, 0x24, [&](const SectionBlock& block, uint32_t) {
		dtp::LookAtRule& out = native->lookAtRules.emplace_back();
		COPY_WORDS(dtp::LookAtRule, priority, tuning, 0x04, 0x24);
		return block.string(record, 0x00, out.name);
	}))
		return malformed<NativeGlobalDatabase>("table of looks");
	if (!forEach(record, block, 0x24, out.numFacts, 0x18, [&](const SectionBlock& block, uint32_t) {
		BarkFact& out = native->facts.emplace_back();
		COPY_WORDS(BarkFact, type, numValues, 0x04, 0x14);
		uintptr_t values;
		SectionBlock array;
		if (!block.pointer(0x14, values) || (values && !array.find(record, values, out.numValues, 4)))
			return false;
		out.values = reinterpret_cast<const uint32_t*>(values); // numbers
		return block.string(record, 0x00, out.name);
	}))
		return malformed<NativeGlobalDatabase>("fact");
	if (!forEach(record, block, 0x14, out.numFactions, 0x18, [&](const SectionBlock& block, uint32_t) {
		Faction& out = native->factions.emplace_back();
		COPY_WORDS(Faction, flags, numRelations, 0x04, 0x14);
		uintptr_t relations;
		SectionBlock array;
		if (!block.pointer(0x14, relations) || (relations && !array.find(record, relations, out.numRelations, sizeof(Faction::Relation))))
			return false;
		out.relations = reinterpret_cast<const Faction::Relation*>(relations); // numbers
		return block.string(record, 0x00, out.name);
	}))
		return malformed<NativeGlobalDatabase>("faction");
	out.factions = native->factions.empty() ? nullptr : native->factions.data();
	out.facts = native->facts.empty() ? nullptr : native->facts.data();
	out.lookAtRules = native->lookAtRules.empty() ? nullptr : native->lookAtRules.data();
	out.goals = native->goals.empty() ? nullptr : native->goals.data();
	out.scaleformStrings = native->scaleformStrings.empty() ? nullptr : native->scaleformStrings.data();
	out.barkEvents = native->barkEvents.empty() ? nullptr : native->barkEvents.data();
	return native;
}

std::unique_ptr<NativeGlobalPlayerInfo> convertGlobalPlayerInfo(const SectionRecord& record, uintptr_t address) {
	auto native = std::make_unique<NativeGlobalPlayerInfo>();
	SectionBlock block, upgrades, array;
	uintptr_t jensens, upgradesAt, values, overrides, effects;
	if (!block.find(record, address, 1, playerInfoBytes) || !block.pointer(0x00, upgradesAt) || !block.pointer(0xE4C, jensens))
		return malformed<NativeGlobalPlayerInfo>("GlobalPlayerInfo");
	{
		GlobalPlayerInfo& out = native->data;
		COPY_WORDS(GlobalPlayerInfo, pad4, padC94, 0x04, 0xE48);
		out.numJensens = block.raw(0xE48);
		if (out.numJensens && !array.find(record, jensens, out.numJensens, 2, 2))
			return malformed<NativeGlobalPlayerInfo>("list of player models");
		out.jensens = reinterpret_cast<uint16_t*>(jensens);
		out.upgradeInfo = &native->upgradeInfo;
	}
	// Required, the augmentation system does not check it
	if (!upgrades.find(record, upgradesAt, 1, upgradeInfoBytes) || !upgrades.pointer(0x0C, values) ||
		!upgrades.pointer(0x14, overrides) || !upgrades.pointer(0x1C, effects))
		return malformed<NativeGlobalPlayerInfo>("upgrade info");
	UpgradeInfo& out = native->upgradeInfo;
	out.numAugmentations = upgrades.raw(0x00);
	if (!forEach(record, upgrades, 0x04, out.numAugmentations, 4, [&](const SectionBlock& id, uint32_t) {
		native->augmentations.push_back(id.word(0));
		return true;
	}))
		return malformed<NativeGlobalPlayerInfo>("list of augmentations");
	out.augmentations = native->augmentations.empty() ? nullptr : native->augmentations.data();
	out.numInitialValues = upgrades.raw(0x08);
	if (out.numInitialValues && !array.find(record, values, out.numInitialValues, sizeof(UpgradeInitialValue)))
		return malformed<NativeGlobalPlayerInfo>("upgrade info");
	out.initialValues = reinterpret_cast<UpgradeInitialValue*>(values);
	out.numOverrides = upgrades.raw(0x10);
	out.numEffects = upgrades.raw(0x18);
	if ((out.numOverrides && !array.find(record, overrides, out.numOverrides, sizeof(UpgradeInitialValue))) ||
		(out.numEffects && !array.find(record, effects, out.numEffects, sizeof(PlayerEffect))))
		return malformed<NativeGlobalPlayerInfo>("upgrade info");
	out.overrides = reinterpret_cast<UpgradeInitialValue*>(overrides);
	out.effects = reinterpret_cast<PlayerEffect*>(effects);
	return native;
}

std::unique_ptr<NativeGlobalLoading> convertGlobalLoading(const SectionRecord& record, uintptr_t address) {
	auto native = std::make_unique<NativeGlobalLoading>();
	GlobalLoading& out = native->data;
	SectionBlock block;
	if (!block.find(record, address, 1, loadingBytes))
		return malformed<NativeGlobalLoading>("GlobalLoading");
	COPY_WORDS(GlobalLoading, unknown, unknown, 0x00, 0x08);
	out.numMarks = block.raw(0x08);
	COPY_WORDS(GlobalLoading, unknown10, unknown10, 0x10, 0x144);
	if (!forEach(record, block, 0x0C, out.numMarks, 4, [&](const SectionBlock& block, uint32_t) {
		native->marks.push_back(block.opaque<IMaterial>(0));
		return true;
	}))
		return malformed<NativeGlobalLoading>("list of marks");
	out.marks = native->marks.empty() ? nullptr : native->marks.data();
	out.pp_defaultInputs = block.opaque<dtp::PPDefaultInputs>(0x144); // unknown layout, not used
	COPY_WORDS(GlobalLoading, dword14C, dword150, 0x14C, 0x154);
	COPY_WORDS(GlobalLoading, inputIndex158, dword16C, 0x158, 0x170);
	out.dword178 = block.word(0x178);
	out.dword180 = block.word(0x180);
	out.dword188 = block.word(0x188);
	out.dword190 = block.word(0x190);
	out.dword198 = block.word(0x198);
	COPY_WORDS(GlobalLoading, dword1A4, dword1BC, 0x1A4, 0x1C0);

	const struct { uint32_t offset; dtp::PPActiveSet *&set; } sets[] = {
		{0x148, out.pp_cinefx}, {0x154, out.pp_animation}, {0x170, out.pp_scaleform}, {0x174, out.pp_health},
		{0x17C, out.pp_concussion}, {0x184, out.pp_gas}, {0x18C, out.pp_alcohol}, {0x194, out.pp_emp},
		{0x19C, out.pp_gamemenu}, {0x1A0, out.pp_xray}, {0x1C0, out.pp_1C0}
	};
	for (auto& [offset, set] : sets) {
		uintptr_t source;
		if (!block.pointer(offset, source))
			return malformed<NativeGlobalLoading>("active set");
		if (!source)
			continue;
		auto [it, added] = native->activeSets.try_emplace(source);
		if (added && !convertActiveSet(record, source, it->second))
			return malformed<NativeGlobalLoading>("active set");
		set = &it->second;
	}
	return native;
}

static void *objectData(Object *object, const char *name) {
	void *data = object ? object->data : nullptr;
	if (!data)
		fprintf(stderr, "Global data: %s is missing\n", name);
	return data;
}

#ifdef ICARUS_NATIVE_RESOURCES
// The converted data belongs to the resource, like the payload on x86
template<class Native>
static Native *nativeData(ResolveObject *resolveObject, void *data, std::unique_ptr<Native> (*convert)(const SectionRecord&, uintptr_t)) {
	if (!resolveObject || !resolveObject->m_pRecord)
		return nullptr;
	if (!resolveObject->nativeRoot)
		resolveObject->nativeRoot = convert(*resolveObject->m_pRecord, reinterpret_cast<uintptr_t>(data));
	return static_cast<Native*>(resolveObject->nativeRoot.get());
}
#endif

GlobalDatabase *getGlobalDatabase(ObjectTracker *tracker) {
	void *data = objectData(tracker ? tracker->objBlob : nullptr, "GlobalDatabase");
	if (!data)
		return nullptr;
#ifdef ICARUS_NATIVE_RESOURCES
	auto *native = nativeData(tracker->resolveObject, data, convertGlobalDatabase);
	return native ? &native->data : nullptr;
#else
	return static_cast<GlobalDatabase*>(data);
#endif
}

GlobalPlayerInfo *getGlobalPlayerInfo(ObjectTracker *tracker) {
	void *data = objectData(tracker ? tracker->objBlob : nullptr, "GlobalPlayerInfo");
	if (!data)
		return nullptr;
#ifdef ICARUS_NATIVE_RESOURCES
	auto *native = nativeData(tracker->resolveObject, data, convertGlobalPlayerInfo);
	return native ? &native->data : nullptr;
#else
	return static_cast<GlobalPlayerInfo*>(data);
#endif
}

void loadSoundGroups(ObjectTracker *tracker) {
	const Object *object = tracker ? tracker->objBlob : nullptr;
	const uintptr_t data = object && object->dtpData ? reinterpret_cast<uintptr_t>(object->dtpData->TuneDataPtr) : 0;
#ifdef ICARUS_NATIVE_RESOURCES
	const SectionRecord *record = tracker && tracker->resolveObject ? tracker->resolveObject->m_pRecord.get() : nullptr;
	const bool loaded = data && record && gSoundGroups.Load(record, data);
#else
	const bool loaded = data && gSoundGroups.Load(nullptr, data);
#endif
	if (!loaded)
		fprintf(stderr, "Global data: globalsoundinfo is missing or malformed\n");
}

uint32_t getControllerFactory(ObjectTracker *tracker) {
	const Object *object = tracker ? tracker->objBlob : nullptr;
	const void *data = object && object->dtpData ? object->dtpData->TuneDataPtr : nullptr;
	if (!data) {
		fprintf(stderr, "Global data: globalscripting is missing\n");
		return 0;
	}
#ifdef ICARUS_NATIVE_RESOURCES
	SectionBlock block;
	if (!tracker->resolveObject || !tracker->resolveObject->m_pRecord ||
		!block.find(*tracker->resolveObject->m_pRecord, reinterpret_cast<uintptr_t>(data), 1, 4)) {
		fprintf(stderr, "Global data: malformed globalscripting\n");
		return 0;
	}
	return block.raw(0);
#else
	return *static_cast<const uint32_t*>(data);
#endif
}

DefaultScripts getDefaultScripts(ObjectTracker *tracker) {
	void *data = objectData(tracker ? tracker->objBlob : nullptr, "generalbank");
	if (!data)
		return {};
#ifdef ICARUS_NATIVE_RESOURCES
	SectionBlock block;
	if (!tracker->resolveObject || !tracker->resolveObject->m_pRecord ||
		!block.find(*tracker->resolveObject->m_pRecord, reinterpret_cast<uintptr_t>(data), 1, 0xC8)) {
		fprintf(stderr, "Global data: malformed generalbank\n");
		return {};
	}
	return {block.raw(0xBC), block.raw(0xC0), block.raw(0xC4)};
#else
	auto *words = static_cast<uint32_t*>(data);
	return {words[0xBC / 4], words[0xC0 / 4], words[0xC4 / 4]};
#endif
}

GlobalLoadingData getGlobalLoading(ResolveObject *resolveObject) {
	void *data = objectData(resolveObject && resolveObject->m_pRecord ? (Object*)resolveObject->getRootWrapped() : nullptr, "GlobalLoading");
	void *effects = g_resolveSections[7]->GetResolveBasePointer(kEffectsDtp);
	if (data && !effects)
		fprintf(stderr, "Global data: post-processing effects are missing\n");
	if (!data || !effects)
		return {};
#ifdef ICARUS_NATIVE_RESOURCES
	auto *native = nativeData(resolveObject, data, convertGlobalLoading);
	if (native && !native->effects)
		native->effects = convertVarPassTex(*resolveObject->m_pRecord, reinterpret_cast<uintptr_t>(effects));
	if (!native || !native->effects)
		return {};
	return {&native->data, &native->effects->blobs};
#else
	return {static_cast<GlobalLoading*>(data), static_cast<dtp::PPVarPassTexBlobs*>(effects)};
#endif
}
