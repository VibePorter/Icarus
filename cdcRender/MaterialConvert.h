#pragma once
#include <cstdint>
#include <unordered_map>
#include <vector>
#include "MaterialData.h"

// Pointer handling for serialized materials, independent of any graphics device.
// Every pointer in a material payload is a DRM relocation.

namespace cdc {

struct SectionRecord;

// Refers to shaders and textures only. Nothing points into the payload, which
// can be freed after conversion. Moving keeps the pointers in blob valid.
struct NativeMaterial {
	struct Pass {
		MaterialBlobSub data {};
		std::vector<MaterialTexRef> psTextures, vsTextures;
		std::vector<char> psConstants, vsConstants;
	};
	MaterialBlob blob {};
	// Keyed by payload address, so that parts used twice stay shared
	std::unordered_map<uintptr_t, Pass> passes;
	std::unordered_map<uintptr_t, std::vector<uint32_t>> inputSpecs;
};

// Rows in the constant buffer that PCDX11Material creates for each pass
constexpr uint32_t kMaterialConstantRows = 32;

// Returns false, leaving `out` alone, if a part exceeds its section or would
// index outside the tables used for drawing. Absent passes, shaders, textures
// and input specs convert to null.
bool convertMaterial(const SectionRecord& record, uint32_t section, NativeMaterial& out);

}
