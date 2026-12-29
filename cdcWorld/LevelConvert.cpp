#include <cstdio>
#include <cstring>
#include <unordered_map>
#include "LevelConvert.h"
#include "cdcResource/BlockCopy.h"
#include "IntroExtraDataConvert.h"
#include "postprocessing/ActiveSetConvert.h"
#undef crc32 // miniz.h renames it, but it is a member of IMFRef

namespace cdc {
namespace {

using dtp::ADMD;
using dtp::IMFRef;
using dtp::Intro;
using dtp::UnitData;
using PostProcessing = UnitData::PostProcessing;
using Block = SectionBlock;

constexpr uint32_t levelBytes = 0x54, terrainBytes = 0x24, portalBytes = 0x100, admdBytes = 0xB0, introBytes = 0x70,
	imfRefBytes = 0x90, overrideBytes = 8, unitDataBytes = 0x148, postprocessingBytes = 0x130;
constexpr uint32_t playerObject = 0x12, playerIntroType = 0x40B; // see STREAM_LevelLoadAndInit

struct Converter {
	const SectionRecord& record;
	NativeLevel& native;

	bool terrain(uintptr_t address) {
		Terrain& out = native.terrain;
		Block block;
		if (!block.find(record, address, 1, terrainBytes))
			return false;
		COPY_WORDS(Terrain, word0, num_signalConnections, 0x00, 0x04);
		out.countWaterSurfaces = block.word(0x08);
		out.pptrC = block.opaque<void*>(0x0C);
		out.ptr10 = block.opaque<void>(0x10);
		out.numMatricesAndCDLinks = block.word(0x14);
		out.matricesAndCDLinks = block.opaque<Matrix>(0x18);
		out.numCollisionData = block.word(0x1C);
		out.collisionData = block.opaque<Mesh>(0x20);
		native.portals.resize(out.num_signalConnections);
		out.signalConnections = native.portals.empty() ? nullptr : native.portals.data();
		return forEach(record, block, 0x04, out.num_signalConnections, portalBytes, [&](const Block& block, uint32_t i) {
			StreamUnitPortal& out = native.portals[i];
			COPY_WORDS(StreamUnitPortal, name, dword8C, 0x00, 0x90);
			COPY_WORDS(StreamUnitPortal, dword94, paddingC0, 0x94, 0x100); // 90 is set at run time
			return true;
		});
	}

	bool unitData(uintptr_t address) {
		Block unit;
		uintptr_t postprocessing, activeSet;
		if (!unit.find(record, address, 1, unitDataBytes) || !unit.pointer(0x144, postprocessing) ||
			!unit.string(record, 0x00, native.unitData.name))
			return false;
		{
			UnitData& out = native.unitData;
			const Block& block = unit;
			COPY_WORDS(UnitData, dword4, dword140, 0x04, 0x144);
		}
		if (!postprocessing)
			return true;

		PostProcessing& out = native.postprocessing;
		Block block;
		if (!block.find(record, postprocessing, 1, postprocessingBytes) || !block.pointer(0x11C, activeSet))
			return false;
		COPY_WORDS(PostProcessing, gap0, gap110, 0x00, 0x11C);
		COPY_WORDS(PostProcessing, dword120, dword12C, 0x120, 0x130);
		if (activeSet) {
			if (!convertActiveSet(record, activeSet, native.activeSet))
				return false;
			out.ppactiveset = &native.activeSet;
		}
		native.unitData.postprocessing = &out;
		return true;
	}

	bool intro(const Block& block, Intro& out) {
		uintptr_t extraData, streamGroup;
		if (!block.pointer(0x44, extraData) || !block.pointer(0x5C, streamGroup))
			return false;
		COPY_WORDS(Intro, rotation, field43, 0x00, 0x44);
		COPY_WORDS(Intro, field48, field58_extraData2, 0x48, 0x5C);
		COPY_WORDS(Intro, field_60, field_60, 0x60, 0x70);
		out.extraData1 = reinterpret_cast<void*>(extraData); // depends on the object, which is not loaded yet
		if (out.objectListIndex == playerObject && extraData) {
			// The engine reads this one while it loads the level.
			Block extra;
			if (!extra.find(record, extraData, 1, 4) || (extra.raw(0) == playerIntroType && extra.at->remaining < 0x30))
				return false;
		}
		return native.cells->streamGroup(record, streamGroup, out.sceneCellIdent);
	}

	bool imfRef(const Block& block, IMFRef& out, std::vector<IMFRef::MaterialOverride>& overrides) {
		uintptr_t fixedTransform;
		const char *drmName;
		Block matrix;
		if (!block.pointer(0x40, fixedTransform) || !block.string(record, 0x44, out.m_debugName) ||
			!block.string(record, 0x4C, drmName) ||
			(fixedTransform && !matrix.find(record, fixedTransform, 1, sizeof(IMFRef::FixedMatrix))))
			return false;
		COPY_WORDS(IMFRef, m_transform, m_transform, 0x00, 0x40);
		out.m_pFixedTransform = reinterpret_cast<IMFRef::FixedMatrix*>(fixedTransform);
		out.dtpID = block.word(0x48);
		out.m_imfDRMName = const_cast<char*>(drmName);
		COPY_WORDS(IMFRef, crc32, dword6C, 0x50, 0x70);
		out.m_numOverrideMaterials = block.raw(0x70);
		COPY_WORDS(IMFRef, dword78, dword80, 0x78, 0x84);
		// m_pData and m_pResolveObject are set at run time
		out.engine_cellNamePtr = block.word(0x8C);
		if (!forEach(record, block, 0x74, out.m_numOverrideMaterials, overrideBytes, [&](const Block& item, uint32_t) {
			uintptr_t material;
			if (!item.pointer(4, material))
				return false;
			overrides.push_back({item.word(0), reinterpret_cast<IMaterial*>(material)}); // a runtime object
			return true;
		}))
			return false;
		out.m_overrideMaterials = overrides.empty() ? nullptr : overrides.data();
		return true;
	}

	bool markers(const Block& admd) {
		std::unordered_map<uintptr_t, dtp::sfxmarker*> converted; // preserves shared markers
		return forEach(record, admd, 0x5C, admd.raw(0x58), 4, [&](const Block& item, uint32_t) {
			const uintptr_t source = item.address(0);
			dtp::sfxmarker *&marker = converted[source];
			if (!marker) {
				auto storage = convertSfxMarker(record, source, native.sounds);
				if (!storage) // also when null
					return false;
				marker = &storage->marker;
				native.markerStorage.push_back(std::move(storage));
			}
			native.markers.push_back(marker);
			return true;
		});
	}

	const char *admd(uintptr_t address) { // returns the malformed part
		ADMD& out = native.admd;
		Block block;
		if (!block.find(record, address, 1, admdBytes))
			return "ADMD";
		COPY_WORDS(ADMD, numLightTable4, lightTable10, 0x00, 0x14);
		out.numObjects = block.raw(0x14);
		COPY_WORDS(ADMD, smallerObjects, num_signals, 0x1C, 0x4C);
		out.signals = block.opaque<UnitBlobSignal>(0x4C);
		COPY_WORDS(ADMD, dword50, dword54, 0x50, 0x58);
		out.m_SfxMarkerCount = block.raw(0x58);
		// SfxMarkers has no users. Its elements are not contiguous here.
		COPY_WORDS(ADMD, dword64, dwordA0, 0x64, 0xA4);
		out.numIMFRefs = block.raw(0xA4);
		out.dwordAC = block.word(0xAC);

		if (!forEach(record, block, 0x18, out.numObjects, introBytes, [&](const Block& item, uint32_t) {
			return intro(item, native.intros.emplace_back());
		}))
			return "intro";
		if (!markers(block))
			return "sound marker";
		if (!forEach(record, block, 0xA8, out.numIMFRefs, imfRefBytes, [&](const Block& item, uint32_t) {
			return imfRef(item, native.imfRefs.emplace_back(), native.materialOverrides.emplace_back());
		}))
			return "IMF reference";
		out.objects = native.intros.empty() ? nullptr : native.intros.data();
		out.m_ppSfxMarkers = native.markers.empty() ? nullptr : native.markers.data();
		out.imfrefs = native.imfRefs.empty() ? nullptr : native.imfRefs.data();
		return nullptr;
	}

	const char *convert(uintptr_t address) {
		Level& out = native.level;
		Block block;
		uintptr_t terrainAt, unitDataAt, admdAt, cellsAt;
		if (!block.find(record, address, 1, levelBytes) || !block.pointer(0x00, terrainAt) || !block.pointer(0x2C, unitDataAt) ||
			!block.pointer(0x30, admdAt) || !block.pointer(0x50, cellsAt))
			return "header";
		COPY_WORDS(Level, float4, dword28, 0x04, 0x2C);
		COPY_WORDS(Level, dword34, dword4C, 0x34, 0x50);

		// Some units have no cells, but intros can refer to stream groups.
		native.cells = cellsAt ? convertCellGroup(record, cellsAt) : std::make_unique<NativeCellGroup>();
		if (!native.cells)
			return "cell group";
		if (cellsAt)
			out.pSceneData = &native.cells->data;
		if (const char *part = admd(admdAt))
			return part;
		out.admdData = &native.admd;
		if (unitDataAt) {
			if (!unitData(unitDataAt))
				return "unit data";
			out.unitData = &native.unitData;
		}
		if (terrainAt) {
			if (!terrain(terrainAt))
				return "terrain";
			out.terrain = &native.terrain;
		}
		return nullptr;
	}
};

}

NativeLevel::~NativeLevel() = default;

void *NativeLevel::convertIntroExtra(const SectionRecord& record, uintptr_t address, uint32_t family) {
	const auto [it, added] = introExtraData.try_emplace({address, family});
	if (added) {
		it->second = convertIntroExtraData(record, address, family);
		if (!it->second)
			fprintf(stderr, "Level: malformed intro data for object family %X\n", family);
	}
	return it->second ? it->second->data() : nullptr;
}

std::unique_ptr<NativeLevel> convertLevel(const SectionRecord& record, uintptr_t address) {
	auto level = std::make_unique<NativeLevel>();
	if (const char *part = Converter{record, *level}.convert(address)) {
		fprintf(stderr, "Level: malformed %s\n", part);
		return nullptr;
	}
	return level;
}

}
