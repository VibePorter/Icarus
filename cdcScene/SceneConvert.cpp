#include <cstddef>
#include <cstring>
#include <unordered_map>
#include "CookedBSP.h"
#include "SceneConvert.h"
#include "cdcResource/SectionBlock.h"

namespace cdc {
namespace {

constexpr uint32_t groupBytes = 0x20, groupHeaderBytes = 0x1C, streamGroupBytes = 0x14,
	cellBytes = 0x28, cellHeaderBytes = 0x60, terrainBytes = 0x10;
// These are borrowed, so their layout must not depend on the pointer width.
static_assert(sizeof(CellGroupDataHeader) == groupHeaderBytes);
static_assert(sizeof(CookedBSP::Node) == 0x20 && offsetof(CookedBSP::Node, m_front) == 0x10);
// Copied as one run
static_assert(offsetof(CellDataHeader, word4E) + 2 - offsetof(CellDataHeader, dword4) == 0x4C);

using Block = SectionBlock;

// Depth-first search from nodes 0 to numRoots-1. next(node, i, child) returns false when there is no i-th edge.
template<class Next>
bool acyclic(uint32_t count, uint32_t numRoots, Next next) {
	enum : uint8_t { kNew, kActive, kDone };
	std::vector<uint8_t> state(count);
	struct Step { uint32_t node, edge; };
	std::vector<Step> stack;
	for (uint32_t root = 0; root < numRoots; root++) {
		if (state[root] != kNew)
			continue;
		state[root] = kActive;
		stack.push_back({root, 0});
		while (!stack.empty()) {
			const uint32_t node = stack.back().node;
			uint32_t child;
			if (!next(node, stack.back().edge++, child)) {
				state[node] = kDone;
				stack.pop_back();
			} else if (state[child] == kActive) {
				return false;
			} else if (state[child] == kNew) {
				state[child] = kActive;
				stack.push_back({child, 0});
			}
		}
	}
	return true;
}

bool readStreamGroup(const SectionRecord& record, const Block& table, uint32_t offset, CellStreamGroupData& group) {
	group.numCells = table.raw(offset + 4);
	// cells and resolveObject are filled in by the engine
	return table.string(record, offset, group.name) && table.string(record, offset + 0xC, group.streamFileName);
}

struct Converter {
	const SectionRecord& record;
	NativeCellGroup& out;
	// Every leaf that GetCellFromPoint can reach must name one of numCells cells.
	bool bsp(const Block& block, uint32_t offset, uint32_t numNodes, uint32_t numCells, SceneCellBSPNode *&result) const {
		uintptr_t address;
		if (!block.pointer(offset, address))
			return false;
		result = reinterpret_cast<SceneCellBSPNode*>(address);
		if (!numNodes)
			return true;
		Block array;
		if (!array.find(record, address, numNodes, sizeof(CookedBSP::Node)))
			return false;
		if (!numCells)
			return true; // SceneCellContainer does not search without children
		const auto *nodes = reinterpret_cast<const CookedBSP::Node*>(address);
		bool inRange = true;
		return acyclic(numNodes, 1, [&](uint32_t node, uint32_t edge, uint32_t& child) {
			for (; edge < 2; edge++) {
				const auto& side = edge ? nodes[node].m_back : nodes[node].m_front;
				if (side.nodeIndex == CookedBSP::kLeaf) {
					inRange = inRange && (side.cellIndex >> 31 || side.cellIndex < numCells);
				} else if (side.cellIndex != CookedBSP::kNoCell) {
					child = side.nodeIndex;
					if (child < numNodes)
						return true;
					inRange = false;
				}
			}
			return false;
		}) && inRange;
	}

	static bool terrain(const Block& block, uint32_t offset, CellTerrainData& to) {
		uintptr_t address;
		if (!block.pointer(offset, address))
			return false;
		to.pTerrain = reinterpret_cast<IRenderTerrain*>(address); // a runtime object
		to.flags = block.raw(offset + 4);
		to.lightMask = block.raw(offset + 8);
		to.pUserData = block.opaque<void>(offset + 0xC);
		return true;
	}

	// Without terrains the section ends after their number
	bool terrains(const Block& group, uint32_t offset, std::unique_ptr<char[]>& storage, CellStreamData *&result) const {
		uintptr_t address;
		Block block;
		if (!group.pointer(offset, address))
			return false;
		if (!address)
			return true;
		if (!block.find(record, address, 1, 4))
			return false;
		const uint32_t count = block.raw(0);
		if (count > (block.at->remaining - 4) / terrainBytes)
			return false;
		storage = std::make_unique<char[]>(sizeof(CellStreamData) + count * sizeof(CellTerrainData));
		result = reinterpret_cast<CellStreamData*>(storage.get());
		result->numTerrains = count;
		for (uint32_t i = 0; i < count; i++)
			if (!terrain(block, 4 + i * terrainBytes, result->terrains[i]))
				return false;
		return true;
	}

	bool cell(uintptr_t address, uint32_t numTotalCells, NativeCellGroup::Cell& cell) {
		Block data, header, terrainBlock;
		uintptr_t headerAt, terrainAt, streamGroupAt;
		if (!data.find(record, address, 1, cellBytes) || !data.pointer(0, headerAt) || !data.pointer(4, terrainAt) ||
			!header.find(record, headerAt, 1, cellHeaderBytes))
			return false;

		CellDataHeader& h = cell.header;
		std::memcpy(&h.dword4, header.start + 4, 0x4C);
		const char *name;
		if (!header.string(record, 0, name) || !header.pointer(0x50, streamGroupAt))
			return false;
		h.name = const_cast<char*>(name);
		for (uint32_t *unknown : {&h.dword4, &h.dword8, &h.dwordC, &h.dword30, &h.dword3C})
			*unknown = header.word(uint32_t(reinterpret_cast<char*>(unknown) - reinterpret_cast<char*>(&h.dword4)) + 4);
		if (!out.streamGroup(record, streamGroupAt, h.streamGroup50))
			return false;
		h.streamGroupDtp54 = header.word(0x54);
		h.dword58 = header.opaque<void>(0x58);
		h.pmatrix_or_imfref_5C = header.word(0x5C);
		if (h.numChildCells && h.firstChildIndex + h.numChildCells > numTotalCells)
			return false;

		if (terrainAt) {
			if (!terrainBlock.find(record, terrainAt, 1, terrainBytes) || !terrain(terrainBlock, 0, cell.terrain))
				return false;
			cell.data.pTerrainData = &cell.terrain;
		}

		uintptr_t mesh;
		if (!data.pointer(0x20, mesh) || !bsp(data, 0x1C, h.numBSPNodes, h.numChildCells, cell.data.bspNodes))
			return false;
		cell.data.pHeader = &h;
		cell.data.dword8 = data.word(0x08);
		cell.data.dwordC = data.word(0x0C);
		cell.data.dword10 = data.word(0x10);
		cell.data.dword14 = data.word(0x14);
		cell.data.dword18 = data.word(0x18);
		cell.data.renderMesh = reinterpret_cast<RenderMesh*>(mesh); // a runtime object
		cell.data.portals = data.opaque<CellBlobPortals>(0x24);
		return true;
	}

	bool convert(uintptr_t address) {
		Block group, block;
		uintptr_t headerAt, streamGroupsAt, symbolsAt, cellsAt;
		if (!group.find(record, address, 1, groupBytes) || !group.pointer(0, headerAt) || !group.pointer(0xC, streamGroupsAt) ||
			!group.pointer(0x10, symbolsAt) || !group.pointer(0x14, cellsAt) ||
			!block.find(record, headerAt, 1, groupHeaderBytes))
			return false;
		auto *header = reinterpret_cast<CellGroupDataHeader*>(headerAt);
		const uint32_t numCells = header->numTotalCells;
		if (header->numToplevelCells > numCells ||
			!bsp(group, 8, header->numBSPNodes, header->numToplevelCells, out.data.bspNodes))
			return false;

		if (header->numStreamGroups) {
			if (!block.find(record, streamGroupsAt, header->numStreamGroups, streamGroupBytes))
				return false;
			out.streamGroups.resize(header->numStreamGroups);
			for (uint32_t i = 0; i < header->numStreamGroups; i++) {
				if (!readStreamGroup(record, block, i * streamGroupBytes, out.streamGroups[i]))
					return false;
				out.streamGroupsBySource[streamGroupsAt + i * streamGroupBytes] = &out.streamGroups[i];
			}
		}

		if (header->numSymbols) {
			if (!block.find(record, symbolsAt, header->numSymbols, 4))
				return false;
			out.symbols.resize(header->numSymbols);
			// Some cooked groups store offsets into a string pool immediately
			// after the offsets. Others relocate this table as pointers.
			bool hasRelocations = false, hasOffsets = false;
			for (uint32_t i = 0; i < header->numSymbols; ++i) {
				hasRelocations |= block.slot(i * 4) != nullptr;
				hasOffsets |= block.raw(i * 4) != 0;
			}
			const bool pooled = !hasRelocations && hasOffsets && block.raw(0) == 0;
			const auto poolOffset = header->numSymbols * 4;
			for (uint32_t i = 0; i < header->numSymbols; ++i) {
				if (pooled) {
					const auto offset = block.raw(i * 4);
					const auto available = block.at->remaining - poolOffset;
					if (offset >= available) return false;
					const auto *text = block.start + poolOffset + offset;
					if (!std::memchr(text, 0, available - offset)) return false;
					out.symbols[i] = text;
				} else if (!block.string(record, i * 4, out.symbols[i])) {
					return false;
				}
			}
		}

		if (numCells) {
			if (!block.find(record, cellsAt, numCells, 4))
				return false;
			std::unordered_map<uintptr_t, CellData*> converted; // preserves shared cells
			out.cells.resize(numCells);
			for (uint32_t i = 0; i < numCells; i++) {
				const uintptr_t source = block.address(i * 4);
				CellData *&data = converted[source];
				if (!data) {
					auto native = std::make_unique<NativeCellGroup::Cell>();
					if (!cell(source, numCells, *native)) // also when null
						return false;
					data = &native->data;
					out.cellStorage.push_back(std::move(native));
				}
				out.cells[i] = data;
			}
			// A cell must not contain itself.
			if (!acyclic(numCells, numCells, [&](uint32_t index, uint32_t edge, uint32_t& child) {
				const auto& h = *out.cells[index]->pHeader;
				child = h.firstChildIndex + edge;
				return edge < h.numChildCells;
			}))
				return false;
		}

		out.data.header = header;
		out.data.admd_maybe = group.word(4);
		out.data.streamgroups = out.streamGroups.empty() ? nullptr : out.streamGroups.data();
		out.data.symbols = out.symbols.empty() ? nullptr : out.symbols.data();
		out.data.cells = out.cells.empty() ? nullptr : out.cells.data();
		return terrains(group, 0x18, out.voidTerrain, out.data.void_terrain_maybe) &&
			terrains(group, 0x1C, out.exteriorTerrain, out.data.exterior_terrain_maybe);
	}
};

}

bool NativeCellGroup::streamGroup(const SectionRecord& record, uintptr_t address, CellStreamGroupData *&result) {
	result = nullptr;
	if (!address)
		return true;
	auto& group = streamGroupsBySource[address];
	if (!group) {
		Block block;
		auto other = std::make_unique<CellStreamGroupData>();
		if (!block.find(record, address, 1, streamGroupBytes) || !readStreamGroup(record, block, 0, *other))
			return false;
		group = other.get();
		otherStreamGroups.push_back(std::move(other));
	}
	result = group;
	return true;
}

std::unique_ptr<NativeCellGroup> convertCellGroup(const SectionRecord& record, uintptr_t address) {
	auto group = std::make_unique<NativeCellGroup>();
	Converter converter {record, *group};
	return converter.convert(address) ? std::move(group) : nullptr;
}

}
