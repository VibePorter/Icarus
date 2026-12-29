#pragma once
#include <cstdint>
#include <memory>
#include <vector>
#include "cdc/dtp/postprocessing.h"

namespace cdc {

struct SectionRecord;

// Variables, passes and textures of the post-processing effects. Names stay in the payload,
// which must outlive this.
struct NativeVarPassTex {
	dtp::PPVarPassTexBlobs blobs{};
	std::vector<dtp::PPVariableBlob> variables;
	std::vector<dtp::PPPassBlob> passes;
	std::vector<std::vector<dtp::PPPrePassBlob>> prePasses; // of each pass
	std::vector<dtp::PPTextureBlob> textures;
};

// Converts the serialized PPVarPassTexBlobs at `address`. Null if it is malformed. Texture and
// variable indices are not checked here, because PPPass::init skips passes with bad ones.
std::unique_ptr<NativeVarPassTex> convertVarPassTex(const SectionRecord& record, uintptr_t address);

}
