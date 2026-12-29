#include <cstdio>
#include "VarPassTexConvert.h"
#include "cdcResource/BlockCopy.h"

namespace cdc {
namespace {

using namespace dtp;

constexpr uint32_t listsBytes = 0x18, variableBytes = 0x18, passBytes = 0xA0, prePassBytes = 0xA0, textureBytes = 0x1C;
constexpr uint32_t maxPasses = 32; // PPManager has a mask with one bit for each

bool name(const SectionRecord& record, const SectionBlock& block, const char *&out) {
	return block.string(record, 0x00, out);
}

bool material(const SectionBlock& block, uint32_t offset, IMaterial *&out) {
	uintptr_t address;
	if (!block.pointer(offset, address))
		return false;
	out = reinterpret_cast<IMaterial*>(address); // a runtime object
	return true;
}

bool convertPrePass(const SectionRecord& record, const SectionBlock& block, PPPrePassBlob& out) {
	COPY_WORDS(PPPrePassBlob, outputTextureIndex, byte16, 0x04, 0x17);
	COPY_WORDS(PPPrePassBlob, variableIndices, textureIndices, 0x18, 0x98);
	out.builtinShaderType = block.word(0x9C);
	return name(record, block, out.name) && material(block, 0x98, out.material);
}

bool convertPass(const SectionRecord& record, const SectionBlock& block, PPPassBlob& out, std::vector<PPPrePassBlob>& prePasses) {
	out.numPrePasses = block.raw(0x04);
	COPY_WORDS(PPPassBlob, enabled, blendOverPrevious, 0x0C, 0x11);
	COPY_WORDS(PPPassBlob, variableIndices, textureIndices, 0x14, 0x94);
	COPY_WORDS(PPPassBlob, scaleform, canBeDisabledThroughSettings, 0x98, 0x9A);
	out.builtinShaderType = block.word(0x9C);
	if (!name(record, block, out.name) || !material(block, 0x94, out.material) ||
		!forEach(record, block, 0x08, out.numPrePasses, prePassBytes, [&](const SectionBlock& item, uint32_t) {
			return convertPrePass(record, item, prePasses.emplace_back());
		}))
		return false;
	out.prePasses = prePasses.empty() ? nullptr : prePasses.data();
	return true;
}

const char *convert(const SectionRecord& record, uintptr_t address, NativeVarPassTex& native) { // returns the malformed part
	PPVarPassTexBlobs& out = native.blobs;
	SectionBlock lists;
	if (!lists.find(record, address, 1, listsBytes))
		return "header";

	out.variables.size = lists.raw(0x00);
	if (!forEach(record, lists, 0x04, out.variables.size, variableBytes, [&](const SectionBlock& block, uint32_t) {
		PPVariableBlob& out = native.variables.emplace_back();
		COPY_WORDS(PPVariableBlob, format, w, 0x04, 0x18);
		return name(record, block, out.name);
	}))
		return "variable";

	out.passes.size = lists.raw(0x08);
	if (out.passes.size > maxPasses || !forEach(record, lists, 0x0C, out.passes.size, passBytes, [&](const SectionBlock& block, uint32_t) {
		return convertPass(record, block, native.passes.emplace_back(), native.prePasses.emplace_back());
	}))
		return "pass";

	out.textures.size = lists.raw(0x10);
	if (!forEach(record, lists, 0x14, out.textures.size, textureBytes, [&](const SectionBlock& block, uint32_t) {
		PPTextureBlob& out = native.textures.emplace_back();
		COPY_WORDS(PPTextureBlob, dword4, byte18, 0x04, 0x19);
		return name(record, block, out.name);
	}))
		return "texture";

	out.variables.data = native.variables.empty() ? nullptr : native.variables.data();
	out.passes.data = native.passes.empty() ? nullptr : native.passes.data();
	out.textures.data = native.textures.empty() ? nullptr : native.textures.data();
	return nullptr;
}

}

std::unique_ptr<NativeVarPassTex> convertVarPassTex(const SectionRecord& record, uintptr_t address) {
	auto native = std::make_unique<NativeVarPassTex>();
	if (const char *part = convert(record, address, *native)) {
		fprintf(stderr, "Post-processing: malformed %s\n", part);
		return nullptr;
	}
	return native;
}

}
