#pragma once
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>
#include "cdcSceneCookdata.h"

namespace cdc {

struct SectionRecord;

// Cell data with native pointers. Names, symbols, BSP nodes and the group header contain
// no pointers and stay in the payloads, which must outlive this.
struct NativeCellGroup {
	struct Cell {
		CellData data {};
		CellDataHeader header {};
		CellTerrainData terrain {};
	};
	CellGroupData data {};
	std::vector<CellStreamGroupData> streamGroups;
	std::vector<std::unique_ptr<CellStreamGroupData>> otherStreamGroups; // not in the table
	std::unordered_map<uintptr_t, CellStreamGroupData*> streamGroupsBySource; // both, by serialized address
	std::vector<const char*> symbols;
	std::vector<CellData*> cells;
	std::vector<std::unique_ptr<Cell>> cellStorage;
	std::unique_ptr<char[]> voidTerrain, exteriorTerrain; // CellStreamData

	NativeCellGroup() = default;
	NativeCellGroup(const NativeCellGroup&) = delete;
	NativeCellGroup& operator=(const NativeCellGroup&) = delete;

	// Finds or converts the stream group that a pointer refers to, which may be null.
	// Returns false if it is malformed.
	bool streamGroup(const SectionRecord& record, uintptr_t address, CellStreamGroupData *&result);
};

// Converts the serialized CellGroupData at `address`, see Level::pSceneData. Returns null
// if a block leaves its section or if a point lookup could leave the cells or not end.
std::unique_ptr<NativeCellGroup> convertCellGroup(const SectionRecord& record, uintptr_t address);

}
