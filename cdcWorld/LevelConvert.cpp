#include <cstdio>
#include <cstring>
#include <unordered_map>
#include "LevelConvert.h"
#include "cdcResource/BlockCopy.h"
#include "IntroExtraDataConvert.h"
#include "postprocessing/ActiveSetConvert.h"

namespace cdc {
namespace {

using dtp::ADMD;
using dtp::IMFRef;
using dtp::Intro;
using dtp::UnitData;
using PostProcessing = UnitData::PostProcessing;
using Block = SectionBlock;

constexpr uint32_t levelBytes = 0x54, terrainBytes = 0x24, portalBytes = 0x100, admdBytes = 0x110, introBytes = 0x70,
	meshBytes = 0x44, instanceStride = 0x80, instanceBytes = 0x7A, imfRefBytes = 0x90, overrideBytes = 8, unitDataBytes = 0x154, postprocessingBytes = 0x15C, markupBytes = 0x54;
constexpr uint32_t playerObject = 0x12, playerIntroType = 0x40B; // see STREAM_LevelLoadAndInit

struct Converter {
	const SectionRecord& record;
	NativeLevel& native;

	// Vertices, faces and nodes stay where they are. The padding after the last element of an array
	// is not always there.
	bool collision(const Block& terrain, Terrain& out) {
		uintptr_t meshes, instances;
		if (!terrain.pointer(0x18, instances) || !terrain.pointer(0x20, meshes))
			return false;
		out.numMeshInstances = instances ? terrain.word(0x14) : 0;
		out.numMeshes = meshes ? terrain.word(0x1C) : 0;
		Block block;
		if (out.numMeshes && !block.find(record, meshes, out.numMeshes, meshBytes))
			return false;
		native.meshes.resize(out.numMeshes);
		for (uint32_t i = 0; i < out.numMeshes; i++) {
			CollisionMesh& out = native.meshes[i];
			if (!block.find(record, meshes + i * meshBytes, 1, meshBytes))
				return false;
			COPY_WORDS(CollisionMesh, min, max, 0x00, 0x20);
			COPY_WORDS(CollisionMesh, numNodes, depth, 0x2C, 0x44);
			if (!plain(block, 0x20, out.numVertices, out.vertexFormat ? 12 : 6, 0, out.vertices) ||
				!plain(block, 0x24, out.numFaces, sizeof(CollisionFace), 1, out.faces) ||
				!plain(block, 0x28, out.numNodes, sizeof(CollisionNode), 1, out.nodes))
				return false;
		}
		const uint32_t numInstances = out.numMeshInstances;
		if (numInstances > UINT32_MAX / instanceStride || (numInstances &&
			!block.find(record, instances, numInstances * instanceStride - (instanceStride - instanceBytes), 1)))
			return false;
		native.meshInstances.resize(numInstances);
		for (uint32_t i = 0; i < numInstances; i++) {
			CollisionMeshInstance& out = native.meshInstances[i];
			uintptr_t mesh;
			if (!block.find(record, instances + i * instanceStride, 1, instanceBytes) || !block.pointer(0x74, mesh))
				return false;
			COPY_WORDS(CollisionMeshInstance, matrix, max, 0x00, 0x70);
			COPY_WORDS(CollisionMeshInstance, flags, flags, 0x78, 0x7A);
			if (mesh && (mesh < meshes || (mesh - meshes) % meshBytes || (mesh - meshes) / meshBytes >= native.meshes.size()))
				return false;
			out.mesh = mesh ? &native.meshes[(mesh - meshes) / meshBytes] : nullptr;
		}
		out.meshes = native.meshes.empty() ? nullptr : native.meshes.data();
		out.meshInstances = native.meshInstances.empty() ? nullptr : native.meshInstances.data();
		return true;
	}

	template<class T>
	bool plain(const Block& owner, uint32_t offset, uint32_t count, uint32_t stride, uint32_t missing, const T *&out) {
		uintptr_t address;
		if (!owner.pointer(offset, address) || count > UINT32_MAX / stride)
			return false;
		Block block;
		if (count && !block.find(record, address, count * stride - missing, 1))
			return false;
		out = count ? reinterpret_cast<const T*>(address) : nullptr;
		return true;
	}

	bool terrain(uintptr_t address) {
		Terrain& out = native.terrain;
		Block block;
		if (!block.find(record, address, 1, terrainBytes))
			return false;
		COPY_WORDS(Terrain, word0, num_signalConnections, 0x00, 0x04);
		out.countWaterSurfaces = block.word(0x08);
		out.pptrC = block.opaque<void*>(0x0C);
		out.ptr10 = block.opaque<void>(0x10);
		if (!collision(block, out))
			return false;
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
		uintptr_t postprocessing, activeSet, sequencers;
		if (!unit.find(record, address, 1, unitDataBytes) || !unit.pointer(0x144, postprocessing) ||
			!unit.string(record, 0x00, native.unitData.name))
			return false;
		{
			UnitData& out = native.unitData;
			const Block& block = unit;
			COPY_WORDS(UnitData, dword4, dword68, 0x04, 0x6C);
			COPY_WORDS(UnitData, dword70, dword74, 0x70, 0x78);
			COPY_WORDS(UnitData, dword7C, dword140, 0x7C, 0x144);
			COPY_WORDS(UnitData, dword148, startIntro, 0x148, 0x154);
		}
		// A level does without its cinematics if their names are malformed
		const uint32_t numCinematics = unit.raw(0x6C);
		if (numCinematics && !forEach(record, unit, 0x78, numCinematics, 4, [&](const Block& item, uint32_t) {
			return item.string(record, 0, native.cinematics.emplace_back());
		})) {
			fprintf(stderr, "Level: malformed names of cinematics\n");
			native.cinematics.clear();
		}
		native.unitData.numCinematics = uint32_t(native.cinematics.size());
		native.unitData.cinematics = native.cinematics.empty() ? nullptr : native.cinematics.data();
		// The neighbours, 16 bytes each with the name at 12. Nothing else needs them yet.
		const uint32_t numNeighbours = unit.raw(0x64);
		const uintptr_t neighbours = unit.address(0x68);
		Block list;
		if (numNeighbours && numNeighbours <= 64 && neighbours && list.find(record, neighbours, numNeighbours, 16))
			for (uint32_t i = 0; i < numNeighbours && !native.masterUnit; i++) {
				Block entry;
				const char *name = nullptr;
				if (entry.find(record, neighbours + i * 16, 1, 16) && entry.string(record, 12, name) && name &&
					std::strstr(name, "masterunit"))
					native.masterUnit = name;
			}
		if (!postprocessing)
			return true;

		PostProcessing& out = native.postprocessing;
		Block block;
		if (!block.find(record, postprocessing, 1, postprocessingBytes) || !block.pointer(0x11C, activeSet) ||
			!block.pointer(0x158, sequencers))
			return false;
		COPY_WORDS(PostProcessing, gap0, gap110, 0x00, 0x11C);
		COPY_WORDS(PostProcessing, dword120, dword130, 0x120, 0x134);
		COPY_WORDS(PostProcessing, unknown144, unknown144, 0x144, 0x154);
		if (!lights(block, out)) {
			fprintf(stderr, "Level: malformed groups of lights\n");
			native.lightGroups.clear();
			out.numLightAnimations = 0;
			out.lightAnimations = nullptr;
		}
		out.numLightGroups = uint32_t(native.lightGroups.size());
		out.lightGroups = native.lightGroups.empty() ? nullptr : native.lightGroups.data();
		out.numSequencers = block.raw(0x154);
		if (out.numSequencers) {
			Block list;
			if (!list.find(record, sequencers, out.numSequencers, 12))
				return false;
			const auto variable = [&](uint32_t offset) { // a pointer has the id in the file
				const auto *slot = list.slot(offset);
				return slot && slot->kind == 2 ? list.word(offset) : list.raw(offset);
			};
			for (uint32_t i = 0; i < out.numSequencers; i++)
				native.sequencers.push_back({list.word(i * 12), variable(i * 12 + 4), uint8_t(list.start[i * 12 + 8])});
			out.sequencers = native.sequencers.data();
		}
		if (activeSet) {
			if (!convertActiveSet(record, activeSet, native.activeSet))
				return false;
			out.ppactiveset = &native.activeSet;
		}
		native.unitData.postprocessing = &out;
		return true;
	}

	bool lights(const Block& postprocessing, PostProcessing& out) {
		out.numLightAnimations = postprocessing.raw(0x13C);
		return plain(postprocessing, 0x140, out.numLightAnimations, sizeof(dtp::LightAnimations), 0, out.lightAnimations) &&
			forEach(record, postprocessing, 0x138, postprocessing.raw(0x134), 0x10, [&](const Block& item, uint32_t) {
				auto& group = native.lightGroups.emplace_back();
				group.numLights = item.raw(0);
				group.numParts = item.raw(8);
				return plain(item, 4, group.numLights, 4, 0, group.lights) &&
					plain(item, 0xC, group.numParts, 8, 0, reinterpret_cast<const uint64_t*&>(group.parts));
			});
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

	bool markups(const Block& admd) {
		const uint32_t count = admd.raw(0x24);
		Block list;
		uintptr_t address;
		if (!admd.pointer(0x28, address) || (count && !list.find(record, address, count, 4)))
			return false;
		native.markupStorage.resize(count); // does not move from here on
		return forEach(record, admd, 0x28, count, 4, [&](const Block& item, uint32_t i) {
			uintptr_t source;
			Block block;
			if (!item.pointer(0, source) || !source || !block.find(record, source, 1, markupBytes))
				return false;
			dtp::Markup& out = native.markupStorage[i];
			COPY_WORDS(dtp::Markup, matrix, numPoints, 0x00, 0x50);
			native.markups.push_back(&out);
			return plain(block, 0x50, out.numPoints, sizeof(dtp::Markup::Point), 0, out.points);
		});
	}

	const char *admd(uintptr_t address) { // returns the malformed part
		ADMD& out = native.admd;
		Block block;
		if (!block.find(record, address, 1, admdBytes))
			return "ADMD";
		COPY_WORDS(ADMD, numLightTable4, lightTable10, 0x00, 0x14);
		out.numObjects = block.raw(0x14);
		COPY_WORDS(ADMD, smallerObjects, numMarkups, 0x1C, 0x28);
		COPY_WORDS(ADMD, dword2C, num_signals, 0x2C, 0x4C);
		out.signals = block.opaque<UnitBlobSignal>(0x4C);
		COPY_WORDS(ADMD, dword50, dword54, 0x50, 0x58);
		out.m_SfxMarkerCount = block.raw(0x58);
		// SfxMarkers has no users. Its elements are not contiguous here.
		COPY_WORDS(ADMD, dword64, dword68, 0x64, 0x6C);
		COPY_WORDS(ADMD, dword74, dwordA0, 0x74, 0xA4);
		if (!markups(block)) { // nobody finds cover without them
			fprintf(stderr, "Level: malformed markups\n");
			native.markups.clear();
		}
		out.numMarkups = uint32_t(native.markups.size());
		out.markups = native.markups.empty() ? nullptr : native.markups.data();
		uintptr_t waypoints; // people stay where they are without them
		if (!block.pointer(0x70, waypoints) || !convertWaypoints(record, waypoints, block.word(0x6C), native.waypoints))
			fprintf(stderr, "Level: malformed waypoints\n");
		out.numWaypointSets = uint32_t(native.waypoints.sets.size());
		out.waypointSets = native.waypoints.sets.data();
		out.numIMFRefs = block.raw(0xA4);
		out.dwordAC = block.word(0xAC);
		COPY_WORDS(ADMD, unknownB0, unknownB0, 0xB0, 0x108);
		out.numCoverPoints = block.raw(0x108);
		if (!plain(block, 0x10C, out.numCoverPoints, sizeof(dtp::CoverPoint), 0, out.coverPoints)) { // people stay out of cover without them
			fprintf(stderr, "Level: malformed cover points\n");
			out.numCoverPoints = 0;
			out.coverPoints = nullptr;
		}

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
		COPY_WORDS(Level, float4, dword1C, 0x04, 0x20);
		out.soundRooms = block.opaque<const void>(0x28); // checked when it is read
		// People stay where they are without it. What is in it is checked when it is read
		Block mesh;
		const uintptr_t start = block.address(0x20), end = block.address(0x24);
		if (start && end > start && mesh.find(record, start, 1, 4) && end - start <= mesh.at->remaining) {
			out.navMesh = mesh.start;
			out.navMeshEnd = reinterpret_cast<const char*>(end);
		} else if (start || end) {
			fprintf(stderr, "Level: malformed navigation mesh\n");
		}
		COPY_WORDS(Level, dword34, origin, 0x34, 0x50);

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
		else if (it->second->routeSet && !(it->second->route.set = waypoints.At(it->second->routeSet)))
			fprintf(stderr, "Level: a person has a route that is not in the level\n");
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
