#include <cstddef>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <unordered_map>
#include <vector>
#include "ObjectData.h"
#include "ObjectSection.h"
#include "BlockCopy.h"
#include "CharacterData.h"
#include "ResolveObject.h"
#include "cdcAnim/AnimConvert.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcObjects/UberObjectConvert.h"
#include "cdcSound/SoundConvert.h"
#include "cdc/dtp/animgraphcommon.h"
#include "cdcWorld/Object.h"
#include "game/dtp/modularhuman.h"

namespace cdc {

static constexpr uint32_t numObjects = sizeof(objects) / sizeof(objects[0]);

#ifdef ICARUS_NATIVE_RESOURCES
static constexpr uint32_t minPayload = objectfile::objectBytes;
#else
// construct() writes up to and including trackerID
static constexpr uint32_t minPayload = offsetof(Object, trackerID) + sizeof(Object::trackerID);
#endif

#ifdef ICARUS_NATIVE_RESOURCES
namespace {
bool checkedPointer(const SectionRecord::Location& block, uint32_t offset, uintptr_t& value) {
	if (const auto pointer = block.pointerField(offset)) {
		value = *pointer;
		return true;
	}
	const auto* entry = block.record->get(block.section);
	if (!entry || !entry->base() || offset > block.remaining || block.remaining - offset < 4)
		return false;
	if (drm::word(static_cast<const char*>(entry->base()) + block.offset + offset)) return false;
	value = 0;
	return true;
}

struct NativeModel {
	dtp::Model model {};
	SegmentList list {};
	dtp::BoneMap boneMap {}; // entries are borrowed, they contain no pointers
	std::vector<Segment> segments, oldSegments;
	std::unordered_map<uintptr_t, HInfo> infos; // by serialized address, the markers are borrowed
};

bool convertModularHuman(const SectionRecord& record, const SectionBlock& header, dtp::ModularHuman& out) {
	uintptr_t address = header.at->remaining >= 0x4C ? header.address(0x48) : 0;
	if (!address) address = reinterpret_cast<uintptr_t>(header.start) + 8;
	SectionBlock block;
	if (!block.find(record, address, 1, 0x40)) return false;
	out.dword0 = block.word(0);
	out.dword4 = block.word(4);
	out.material8 = block.opaque<IMaterial>(8);
	out.materialC = block.opaque<IMaterial>(0xC);
	out.material10 = block.opaque<IMaterial>(0x10);
	out.upperBody = block.opaque<RenderMesh>(0x14);
	out.material18 = block.opaque<IMaterial>(0x18);
	out.material1C = block.opaque<IMaterial>(0x1C);
	out.hands = block.opaque<RenderMesh>(0x20);
	out.material24 = block.opaque<IMaterial>(0x24);
	out.lowerBody = block.opaque<RenderMesh>(0x28);
	out.material2C = block.opaque<IMaterial>(0x2C);
	out.material30 = block.opaque<IMaterial>(0x30);
	out.material34 = block.opaque<IMaterial>(0x34);
	out.count3C = block.word(0x3C);
	return true;
}
}
#endif

struct ObjectSection::Payload {
	std::unique_ptr<char[]> bytes; // serialized
	uint32_t size = 0;
	BoneSets boneSets;
	CharacterData character;
#ifdef ICARUS_NATIVE_RESOURCES
	Object object {};
	std::vector<dtp::Model*> models;
	std::vector<std::unique_ptr<NativeModel>> modelStorage;
	dtp::ObjectBaseData base {};
	NativeUberObject uber;
	dtp::ModularHuman modular {};
	std::vector<dtp::ObjectBaseData::SoundHandle> sounds;
	std::unique_ptr<NativeSounds> plexes;
	AnimGraphStorage animGraphs;
	std::vector<dtp::AnimGraphRootRef> graphs, hostedGraphs;
#endif
};

#ifdef ICARUS_NATIVE_RESOURCES
// Copy the pointer-free members first..last, serialized at [begin, end).
#define COPY_RUN(first, last, begin, end) do { \
	static_assert(offsetof(Base, last) + sizeof(Base::last) - offsetof(Base, first) == (end) - (begin)); \
	memcpy(reinterpret_cast<char*>(&out) + offsetof(Base, first), raw + (begin), (end) - (begin)); \
} while (0)

// Convert everything except animations and models, which Object shares.
static bool convertBase(
	const SectionRecord& record, uintptr_t address, dtp::ObjectBaseData& out,
	std::vector<dtp::ObjectBaseData::SoundHandle>& sounds, NativeSounds& plexes,
	AnimGraphStorage& animGraphs,
	std::vector<dtp::AnimGraphRootRef>& graphs,
	std::vector<dtp::AnimGraphRootRef>& hostedGraphs)
{
	using Base = dtp::ObjectBaseData;
	const auto at = record.locate(address);
	if (!at || at->remaining < objectfile::baseBytes)
		return false;
	const char *raw = reinterpret_cast<const char*>(address);
	COPY_RUN(dword0, numAnims, 0x00, 0x3C);
	COPY_RUN(word40, hasAnimGraph, 0x40, 0x4C);
	COPY_RUN(numHostedAnimGraphs, numHostedAnimGraphs, 0x50, 0x54);
	COPY_RUN(dword58, numSounds, 0x58, 0x88);
	COPY_RUN(dword8C, dwordB8, 0x8C, 0xBC);
	COPY_RUN(m_scriptTypeID, m_scriptTypeID, 0xC0, 0xC4);
	COPY_RUN(dwordC8, fFE, 0xC8, 0x100);
	COPY_RUN(dword104, hasDeferredLightMaybe, 0x104, 0x130);
	if (at->remaining >= 0x13E) {
		out.isHighlighted = uint8_t(raw[0x13C]);
		out.highlightFromAnyAngle = uint8_t(raw[0x13D]);
	}

	auto pointer = [&](uint32_t site) { return at->pointerField(site).value_or(0); };
	out.TuneDataPtr = reinterpret_cast<void*>(pointer(0xBC));

	std::optional<SectionRecord::Location> array;
	auto readGraphs = [&](uint32_t site, uint32_t count, std::vector<dtp::AnimGraphRootRef>& refs) {
		if (objectfile::findArray(record, pointer(site), count, 8, array) != ObjectData::Status::Ready)
			return false;
		refs.resize(array ? count : 0);
		for (uint32_t i = 0; i < refs.size(); i++) {
			uintptr_t graph, ext;
			if (!checkedPointer(*array, i*8, graph) || !checkedPointer(*array, i*8+4, ext))
				return false;
			refs[i].graph = reinterpret_cast<dtp::AnimStateGraph*>(graph);
			refs[i].ext = reinterpret_cast<dtp::AnimGraphExt*>(ext);
		}
		return true;
	};
	if (!readGraphs(0x4C, out.hasAnimGraph, graphs) ||
		!readGraphs(0x54, out.numHostedAnimGraphs, hostedGraphs))
		return false;
	auto convertGraphs = [&](std::vector<dtp::AnimGraphRootRef>& refs) {
		for (auto& ref : refs) {
			if (ref.ext) {
				const auto extAt = record.locate(reinterpret_cast<uintptr_t>(ref.ext));
				if (!extAt || extAt->remaining < sizeof(dtp::AnimGraphExt)) return false;
				ref.extSize = extAt->remaining;
			}
			if (ref.graph) {
				dtp::AnimStateGraph* graph = nullptr;
				if (!animGraphs.convert(record, reinterpret_cast<uintptr_t>(ref.graph), graph)) return false;
				ref.graph = graph;
			}
		}
		return true;
	};
	if (!convertGraphs(graphs) || !convertGraphs(hostedGraphs))
		return false;
	out.movement = animGraphs.movement(record, pointer(0xBC));
	out.animationLibrary = animGraphs.library(record, pointer(0xC4));
	out.randomSets = animGraphs.randomSets(record, pointer(0xD8), out.dwordD4);
	out.animDelays = animGraphs.delays(record, pointer(0xBC));
	out.animIdle = animGraphs.idle(record, pointer(0xBC));
	if (const auto factors = record.locate(pointer(0x2C)); factors && factors->remaining >= 27 * 4 && pointer(0x2C) % 4 == 0)
		out.resistances = reinterpret_cast<const float*>(pointer(0x2C));
	out.pAnimGraph = graphs.empty() ? nullptr : graphs.data();
	out.pHostedAnimGraphs = hostedGraphs.empty() ? nullptr : hostedGraphs.data();

	const uintptr_t soundAddress = pointer(0x88);
	if (objectfile::findArray(record, soundAddress, out.numSounds, 12, array) != ObjectData::Status::Ready)
		return false;
	sounds.resize(array ? out.numSounds : 0);
	for (uint32_t i = 0; i < sounds.size(); i++) {
		const char *entry = reinterpret_cast<const char*>(soundAddress) + i*12;
		if (!plexes.convert(record, array->pointerField(i*12).value_or(0), sounds[i].m_plex))
			return false;
		sounds[i].word4 = static_cast<uint16_t>(drm::word(entry + 4));
		sounds[i].word6 = static_cast<uint16_t>(drm::word(entry + 4) >> 16);
		sounds[i].dword8 = drm::word(entry + 8);
	}
	out.sounds = sounds.empty() ? nullptr : sounds.data();
	return true;
}

static bool convertSegments(const SectionRecord& record, uintptr_t address, uint32_t count, std::vector<Segment>& segments,
	std::unordered_map<uintptr_t, HInfo>& infos)
{
	std::optional<SectionRecord::Location> at;
	if (objectfile::findArray(record, address, count, objectfile::segmentBytes, at) != ObjectData::Status::Ready)
		return false;
	segments.resize(at ? count : 0);
	for (uint32_t i = 0; i < segments.size(); i++) {
		using Base = Segment;
		Segment& out = segments[i];
		const uint32_t start = i * objectfile::segmentBytes;
		const char *raw = reinterpret_cast<const char*>(address) + start;
		COPY_RUN(pad0, parent, 0x00, 0x3C);
		const uintptr_t info = at->pointerField(start + 0x3C).value_or(0);
		if (!info)
			continue;
		const auto infoAt = record.locate(info);
		if (!infoAt || infoAt->remaining < 0x28)
			return false;
		HInfo result {};
		auto borrow = [&](uint32_t offset, uint32_t& count, auto *&items) {
			const uint32_t number = drm::word(reinterpret_cast<const char*>(info) + offset);
			const uintptr_t start = infoAt->pointerField(offset + 4).value_or(0);
			std::optional<SectionRecord::Location> array;
			if (objectfile::findArray(record, start, number, sizeof(*items), array) != ObjectData::Status::Ready || start % 4)
				return false;
			if (array) {
				count = number;
				items = reinterpret_cast<std::remove_reference_t<decltype(items)>>(start);
			}
			return true;
		};
		if (!borrow(0x00, result.numSpheres, result.spheres) || !borrow(0x08, result.numBoxes, result.boxes) ||
			!borrow(0x10, result.numMarkers, result.markers) || !borrow(0x18, result.numCapsules, result.capsules) ||
			!borrow(0x20, result.numHulls, result.hulls))
			return false;
		out.hInfo = &infos[info];
		*out.hInfo = result;
	}
	return true;
}

static bool convertModel(const SectionRecord& record, uintptr_t address, NativeModel& native) {
	using Base = dtp::Model;
	Base& out = native.model;
	const auto at = record.locate(address);
	if (!at || at->remaining < objectfile::modelBytes)
		return false;
	const char *raw = reinterpret_cast<const char*>(address);
	COPY_RUN(oldNumSegments, numVirtSegments, 0x04, 0x0C);
	COPY_RUN(field_1C, field_28, 0x1C, 0x2C);
	COPY_RUN(field_30, field_40, 0x30, 0x44);
	COPY_RUN(field_54, field_60, 0x54, 0x64);
	COPY_RUN(boneMapHash, boneMapHash, 0x70, 0x74);

	auto pointer = [&](uint32_t site) { return at->pointerField(site).value_or(0); };
	for (uint32_t site : {0x00, 0x10, 0x14, 0x18, 0x2C, 0x44, 0x48, 0x4C, 0x50})
		if (pointer(site))
			fprintf(stderr, "Model: pointer at %X is not converted\n", site);
	out.renderMesh = reinterpret_cast<RenderMesh*>(pointer(0x64)); // a runtime object, not serialized

	if (!convertSegments(record, pointer(0x0C), out.oldNumSegments, native.oldSegments, native.infos))
		return false;
	out.oldSegmentList = native.oldSegments.empty() ? nullptr : native.oldSegments.data();

	if (const uintptr_t list = pointer(0x68)) {
		const auto listAt = record.locate(list);
		if (!listAt || listAt->remaining < 8)
			return false;
		const uint32_t count = drm::word(reinterpret_cast<const char*>(list));
		if (count > INT32_MAX || !convertSegments(record, listAt->pointerField(4).value_or(0), count, native.segments, native.infos))
			return false;
		native.list.numSegments = static_cast<int32_t>(count);
		native.list.segmentList = native.segments.empty() ? nullptr : native.segments.data();
		out.segList = &native.list;
	}

	if (const uintptr_t map = pointer(0x6C)) {
		const auto mapAt = record.locate(map);
		if (!mapAt || mapAt->remaining < 12)
			return false;
		const char *words = reinterpret_cast<const char*>(map);
		const uintptr_t entries = mapAt->pointerField(8).value_or(0);
		native.boneMap.count = drm::word(words);
		native.boneMap.pad = drm::word(words + 4);
		std::optional<SectionRecord::Location> array;
		if (objectfile::findArray(record, entries, native.boneMap.count, sizeof(dtp::BoneMapEntry), array) != ObjectData::Status::Ready)
			return false;
		native.boneMap.entries = reinterpret_cast<dtp::BoneMapEntry*>(entries);
		out.boneMap = &native.boneMap;
	}
	return true;
}
#undef COPY_RUN
#endif

ObjectSection::ObjectSection() : payloads(new Payload[numObjects]) {}
ObjectSection::~ObjectSection() = default;

uint32_t ObjectSection::StartResource(uint32_t sectionId, uint32_t unknown6, uint32_t size, bool& alreadyLoaded) {
	alreadyLoaded = false;
	if (size < minPayload)
		return ~0u;

	auto entry = getByObjectListIndex(sectionId);
	if (!entry) {
		entry = allocObjectSlot(sectionId, 2);
		if (!entry)
			return ~0u;

	} else if (entry->state != 1) {
		if (payloads[entry - objects].size != size)
			return ~0u;
		entry->refCount++;
		alreadyLoaded = true;
		return entry - objects;

	} else {
		// allocated by requestObject, which already set refCount to 1
		entry->state = 2;
	}

	Payload& payload = payloads[entry - objects];
	payload.bytes.reset(new char[size]);
	payload.size = size;
#ifdef ICARUS_NATIVE_RESOURCES
	entry->objBlob = &payload.object;
#else
	entry->objBlob = reinterpret_cast<Object*>(payload.bytes.get());
#endif
	return entry - objects;
}

void ObjectSection::ReleaseResource(uint32_t id) {
	if (id >= numObjects || objects[id].state != 2)
		return;

	ObjectTracker& otr = objects[id];
	if (otr.resolveObject && otr.resolveObject->m_ref <= 0)
		otr.resolveObject = nullptr; // in its final Release

	// Several DRMs can own the same object.
	if (--otr.refCount > 0)
		return;

	payloads[id] = Payload();
	if (otr.resolveObject && otr.resolveObject->resolveReceiver) {
		// requestObject is still waiting for its own DRM
		otr.objBlob = nullptr;
		otr.state = 1;
		otr.refCount = 1;
		return;
	}
	freeObjectSlot(&otr);
}

void ObjectSection::HandleResourceData(uint32_t domainId, void* src, uint32_t size, uint32_t offset) {
	if (domainId >= numObjects || !src || !size)
		return;
	auto &payload = payloads[domainId];
	if (offset > payload.size || size > payload.size - offset)
		return;
	memcpy(payload.bytes.get() + offset, src, size);
}

bool ObjectSection::constructResolved(uint32_t domainId, const SectionRecord& record, uint32_t section) {
	const ObjectData data = readObjectData(record, section);
	if (data.status == ObjectData::Status::Invalid) {
		fprintf(stderr, "Object %u: malformed base data\n", objects[domainId].objectListIndex);
		return false;
	}
	if (data.status == ObjectData::Status::External) {
		fprintf(stderr, "Object %u: base data belongs to a resource that is not a dependency\n", objects[domainId].objectListIndex);
		return false;
	}
	const bool ready = data.status == ObjectData::Status::Ready;
	Object *object = objects[domainId].objBlob;

#ifdef ICARUS_NATIVE_RESOURCES
	Payload& payload = payloads[domainId];
	const char *raw = payload.bytes.get();
	auto u32 = [raw](uint32_t at) { return drm::word(raw + at); };
	auto u16 = [&](uint32_t at) { return static_cast<uint16_t>(drm::word(raw + at)); };
	auto ptr = [&](uint32_t at) { return record.pointerAt(section, at).value_or(0); };

	Object o {};
	o.punsigned4 = reinterpret_cast<uint16_t*>(ptr(0x04));
	if (const auto events = record.locate(ptr(0x04)))
		o.startupEventBytes = events->remaining;
	o.dword8 = u32(0x08);
	o.dwordC = u32(0x0C);
	o.dword10 = u32(0x10);
	o.dword14 = u32(0x14);
	o.word20 = u16(0x20);
	memcpy(o.f22, raw + 0x22, sizeof(o.f22));
	o.dword2C = u32(0x2C);
	o.dword30 = u32(0x30);
	o.word34 = u16(0x34);
	o.numModels = u16(0x36);
	o.numAnims = u16(0x38);
	o.numPatterns = u16(0x3A);
	o.word3C = u16(0x3C);
	memcpy(o.f3E, raw + 0x3E, sizeof(o.f3E));
	uintptr_t models = ptr(0x40);
	o.animations = reinterpret_cast<dtp::AnimEntry*>(ptr(0x44));
	o.patterns = u32(0x48);
	o.dword4C = u32(0x4C);
	o.dword50 = u32(0x50);
	if (const uintptr_t copy = ptr(0x54)) {
		if (copy == data.base)
			o.dtpDataCopy = &payload.base;
		else
			fprintf(stderr, "Object %u: separate base data at 54 is not converted\n", objects[domainId].objectListIndex);
	}
	o.data = reinterpret_cast<void*>(ptr(0x58));
	o.name = reinterpret_cast<char*>(ptr(0x5C));
	o.dword60 = u32(0x60);
	o.word64 = u16(0x64);
	o.word66 = u16(0x66);
	o.word68 = u16(0x68);
	o.word6A = u16(0x6A);
	o.dword6C_lod1_distance_maybe = u32(0x6C);
	o.dword70_lod2_distance_maybe = u32(0x70);
	o.byte74_lod1_model_selector_maybe = raw[0x74];
	o.byte75_lod2_model_selector_maybe = raw[0x75];
	o.dword78 = u32(0x78);
	o.dword7C = u32(0x7C);
	o.dword80 = u32(0x80);
	o.dword84 = u32(0x84);
	o.dword88 = u32(0x88);
	if (ready)
		models = data.models;

	std::vector<uintptr_t> values;
	const uint32_t numModels = ready ? data.numModels : o.numModels;
	const auto status = objectfile::readPointers(record, models, numModels, values);
	if (status != ObjectData::Status::Ready) {
		fprintf(stderr, "Object %u: unusable model table\n", objects[domainId].objectListIndex);
		return false;
	}
	payload.models.clear();
	payload.modelStorage.clear();
	std::unordered_map<uintptr_t, dtp::Model*> converted; // preserves shared models
	for (uintptr_t value : values) {
		dtp::Model *&model = converted[value];
		if (value && !model) {
			auto native = std::make_unique<NativeModel>();
			if (!convertModel(record, value, *native)) {
				fprintf(stderr, "Object %u: unusable model\n", objects[domainId].objectListIndex);
				return false;
			}
			model = &native->model;
			payload.modelStorage.push_back(std::move(native));
		}
		payload.models.push_back(model);
	}
	o.models = payload.models.empty() ? nullptr : payload.models.data();
	if (ready) {
		payload.plexes = std::make_unique<NativeSounds>();
		payload.animGraphs = {};
		if (!convertBase(record, data.base, payload.base, payload.sounds, *payload.plexes, payload.animGraphs, payload.graphs, payload.hostedGraphs)) {
			fprintf(stderr, "Object %u: unusable array or sound in base data\n", objects[domainId].objectListIndex);
			return false;
		}
		payload.base.animations = reinterpret_cast<dtp::AnimEntry*>(data.animations);
		payload.base.models = o.models;
		o.dtpData = &payload.base;
	}
	*object = o;
#else
	if (ready)
		object->models = reinterpret_cast<dtp::Model**>(data.models);
	// Clears the raw word when the reference was filtered or never relocated.
	object->dtpData = reinterpret_cast<dtp::ObjectBaseData*>(data.base);
#endif

	object->trackerID = domainId;
#ifdef ICARUS_NATIVE_RESOURCES
	const uintptr_t firstModel = values.empty() ? 0 : values[0];
#else
	const uintptr_t firstModel = data.numModels && data.models ? drm::word(reinterpret_cast<const char*>(data.models)) : 0;
#endif
	if (ready && !convertBoneSets(record, data.base, countBones(record, firstModel), payloads[domainId].boneSets))
		fprintf(stderr, "Object %u: malformed bone sets\n", objects[domainId].objectListIndex);
	object->boneSets = payloads[domainId].boneSets.table.empty() ? nullptr : payloads[domainId].boneSets.table.data();
	object->character = nullptr;
	if (ready) {
		CharacterData& character = payloads[domainId].character;
		if (!readFace(record, data.base, character.face))
			fprintf(stderr, "Object %u: malformed face\n", objects[domainId].objectListIndex);
		if (!readBarks(record, data.tuneData, character.barks))
			fprintf(stderr, "Object %u: malformed barks\n", objects[domainId].objectListIndex);
		if (!readHealth(record, data.base, data.tuneData, character.health))
			fprintf(stderr, "Object %u: malformed health\n", objects[domainId].objectListIndex);
		character.otherSex = readSex(record, data.tuneData);
		if (!readBodyParts(record, data.base, data.tuneData, character.body))
			fprintf(stderr, "Object %u: malformed parts of the body\n", objects[domainId].objectListIndex);
		if (!readSight(record, data.tuneData, character.sight))
			fprintf(stderr, "Object %u: malformed sight\n", objects[domainId].objectListIndex);
		if (!readSteps(record, data.tuneData, character.steps))
			fprintf(stderr, "Object %u: malformed noise of steps\n", objects[domainId].objectListIndex);
		if (!readRagdollRig(record, data.tuneData, character.ragdoll))
			fprintf(stderr, "Object %u: malformed ragdoll rig\n", objects[domainId].objectListIndex);
		if (!character.face.bones.empty() || !character.barks.barks.empty() || character.health.max > 0.f)
			object->character = &character;
	}
	if (ready) {
		// TODO
		object->numModels = data.numModels;
		object->numAnims = data.numAnims;
		// object->numPatterns = 0; // huh?
		// TODO
		object->animations = reinterpret_cast<dtp::AnimEntry*>(data.animations);
		// TODO
		if (data.tuneData) {
			object->data = reinterpret_cast<void*>(data.tuneData);
			object->dtpDataCopy = object->dtpData;
		}
	}
#ifdef ICARUS_NATIVE_RESOURCES
	SectionBlock tune;
	if (tune.find(record, reinterpret_cast<uintptr_t>(object->data), 1, 8) &&
		(tune.raw(4) & 0xFFFF) == 0xB00B) {
		const auto family = tune.raw(0) >> 16;
		if (family == 2) {
			if (!convertUberObject(record, reinterpret_cast<uintptr_t>(object->data), payload.uber)) {
				fprintf(stderr, "Object %u: malformed uber object properties\n", objects[domainId].objectListIndex);
				return false;
			}
			object->data = &payload.uber.prop;
		} else if (family == 93 && convertModularHuman(record, tune, payload.modular)) {
			object->modularHuman = &payload.modular;
		}
	}
#endif
	printf("object %u domainId=%x dtpData=%p models=%u anims=%u\n",
		objects[domainId].objectListIndex, domainId, (void*)object->dtpData,
		object->numModels, object->numAnims);
	return true;
}

void* ObjectSection::GetBasePointer(uint32_t domainId) {
	return domainId < numObjects ? objects[domainId].objBlob : nullptr;
}

// Relocations are relative to the serialized payload. On x86 both are the same.
void* ObjectSection::GetResolveBasePointer(uint32_t domainId) {
	return domainId < numObjects ? payloads[domainId].bytes.get() : nullptr;
}

uint32_t ObjectSection::FindResource(uint32_t sectionId) {
	// Includes requested objects without data. GetBasePointer returns null for those.
	for (uint32_t i = 0; i < numObjects; i++)
		if (objects[i].state && objects[i].objectListIndex == sectionId)
			return i;
	return ~0u;
}

}
