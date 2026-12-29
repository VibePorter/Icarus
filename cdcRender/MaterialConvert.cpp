#include <cstddef>
#include <cstring>
#include <type_traits>
#include "CommonScene.h" // for RenderGlobalState
#include "MaterialConvert.h"
#include "PayloadView.h"

namespace cdc {
namespace {

using namespace payload;
constexpr uint32_t blobBytes = 0x8C, passesAt = 0x4C, passBytes = 0x58, texRefBytes = 0x10;
constexpr uint32_t specBytes = 16, specElemBytes = 28;
constexpr uint32_t maxInputs = 32; // Direct3D 11 limit, also the size of secondaryData in PCDX11StreamDeclCache
constexpr uint32_t instanceRows = 8; // RenderModelInstanceData::instanceParams
constexpr uint32_t sceneTextures = std::extent_v<decltype(RenderGlobalState::tex14)>;
constexpr uint32_t instanceTextures = std::extent_v<decltype(MaterialInstanceData::pInstanceTextures)>;
static_assert(offsetof(MaterialBlob, dword48) == 0x48); // everything before subMat4C is copied as is
static_assert(sizeof(ShaderInputSpec) == specBytes && sizeof(ShaderInputElem) == specElemBytes);
#ifndef ICARUS_NATIVE_RESOURCES
static_assert(sizeof(MaterialBlob) == blobBytes && offsetof(MaterialBlob, subMat4C) == passesAt);
static_assert(sizeof(MaterialBlobSub) == passBytes && sizeof(MaterialTexRef) == texRefBytes);
#endif

struct Part {
	std::optional<SectionRecord::Location> at;
	Block block {nullptr, 0};

	Part(const SectionRecord& record, uintptr_t address) :
		at(address ? record.locate(address) : std::nullopt)
	{
		if (at)
			block = {reinterpret_cast<const char*>(address), at->remaining};
	}
	// Holds `count` records with 4-byte fields. Block only knows offsets from its own start.
	bool holds(uint32_t offset, uint32_t count, uint32_t stride) const {
		return at && at->offset % 4 == 0 && block.fits(offset, count, stride);
	}
	uint32_t byte(uint32_t offset) const { return uint8_t(block.start[offset]); }
	uintptr_t pointer(uint32_t offset) const { return at->pointerField(offset).value_or(0); }
	template<class T> T *object(uint32_t offset) const { return reinterpret_cast<T*>(pointer(offset)); }
};

// Counts are the four bytes at `counts` of a pass, followed by the table pointer.
bool convertTextures(const SectionRecord& record, const Part& pass, uint32_t counts, uint32_t numSlots, std::vector<MaterialTexRef>& out) {
	const uint32_t countB = pass.byte(counts + 1), endA = pass.byte(counts + 2), beginB = pass.byte(counts + 3);
	uint32_t count = beginB + countB;
	if (count < endA)
		count = endA;
	if (!count)
		return true;
	const Part table(record, pass.pointer(counts + 4));
	if (!table.holds(0, count, texRefBytes))
		return false;

	out.resize(count);
	for (uint32_t i = 0; i < count; i++) {
		const uint32_t raw = i * texRefBytes;
		MaterialTexRef& ref = out[i];
		ref.tex = table.object<TextureMap>(raw);
		std::memcpy(&ref.unknown4, table.block.start + raw + 4, 4);
		ref.dword8 = table.block.word(raw + 8);
		ref.fallbackIndex = uint8_t(table.byte(raw + 12));
		ref.slotIndex = uint8_t(table.byte(raw + 13));
		ref.filter = uint16_t(table.block.half(raw + 14));

		// Drawing takes 0..endA from here, endA..beginB from the scene and the rest from the instance.
		const uint32_t kind = ref.fallbackIndex & 0x1F;
		if (ref.slotIndex >= numSlots ||
			(i >= endA && i < beginB && kind >= sceneTextures) ||
			(i >= beginB && (kind < 1 || kind > instanceTextures)))
			return false;
	}
	return true;
}

// Number of rows, followed by their address
bool convertConstants(const SectionRecord& record, const Part& pass, uint32_t at, std::vector<char>& out) {
	const uint32_t rows = pass.block.word(at);
	if (!rows)
		return true;
	const Part data(record, pass.pointer(at + 4));
	if (!data.at || rows > kMaterialConstantRows || !data.block.fits(0, rows, 16, 1))
		return false;
	out.assign(data.block.start, data.block.start + rows * 16);
	return true;
}

bool convertSpec(const Part& spec, std::vector<uint32_t>& out) {
	if (!spec.holds(0, 1, specBytes))
		return false;
	const uint32_t count = spec.block.word(8);
	if (count > maxInputs || !spec.holds(specBytes, count, specElemBytes))
		return false;
	out.resize((specBytes + count * specElemBytes) / 4);
	std::memcpy(out.data(), spec.block.start, out.size() * 4);

	// Alternatives form linked lists, which have to end.
	const auto next = [&](uint32_t i) { return spec.block.word(specBytes + i * specElemBytes + 4); };
	for (uint32_t i = 0; i < count; i++) {
		uint32_t steps = 0;
		for (uint32_t j = i; j != uint32_t(-1); j = next(j))
			if (j >= count || steps++ == count)
				return false;
	}
	return true;
}

bool convertPass(const SectionRecord& record, uintptr_t address, NativeMaterial& material, NativeMaterial::Pass& out) {
	const Part pass(record, address);
	if (!pass.holds(0, 1, passBytes))
		return false;
	if (!convertTextures(record, pass, 0x14, 16, out.psTextures) ||
		!convertConstants(record, pass, 0x1C, out.psConstants) ||
		!convertTextures(record, pass, 0x24, 4, out.vsTextures) ||
		!convertConstants(record, pass, 0x2C, out.vsConstants))
		return false;

	MaterialBlobSub& data = out.data;
	data.shaderPixel = pass.object<IShaderLib>(0);
	data.shaderVertex = pass.object<IShaderLib>(4);
	data.shaderHull = pass.object<IShaderLib>(8);
	data.shaderDomain = pass.object<IShaderLib>(0xC);
	data.dword10 = pass.block.word(0x10);

	data.psByte14 = uint8_t(pass.byte(0x14));
	data.psRefIndexCountB = uint8_t(pass.byte(0x15));
	data.psRefIndexEndA = uint8_t(pass.byte(0x16));
	data.psRefIndexBeginB = uint8_t(pass.byte(0x17));
	data.psTextureRef = out.psTextures.data();
	data.psBufferSize = pass.block.word(0x1C);
	data.psBufferData = out.psConstants.data();

	data.vsByte24 = uint8_t(pass.byte(0x24));
	data.vsRefIndexCountB = uint8_t(pass.byte(0x25));
	data.vsRefIndexEndA = uint8_t(pass.byte(0x26));
	data.vsRefIndexBeginB = uint8_t(pass.byte(0x27));
	data.vsTextureRef = out.vsTextures.data();
	data.vsBufferSize = pass.block.word(0x2C);
	data.vsBufferData = out.vsConstants.data();

	data.psBufferFirstRow = uint8_t(pass.byte(0x34));
	data.psBufferNumRows = uint8_t(pass.byte(0x35));
	data.vsBufferFirstRow = uint8_t(pass.byte(0x36));
	data.vsBufferNumRows = uint8_t(pass.byte(0x37));
	if ((data.psBufferNumRows && data.psBufferFirstRow + data.psBufferNumRows > int(instanceRows)) ||
		(data.vsBufferNumRows && data.vsBufferFirstRow + data.vsBufferNumRows > int(instanceRows)))
		return false;

	for (uint32_t i = 0; i < 8; i++) {
		const uintptr_t source = pass.pointer(0x38 + i * 4);
		if (!source)
			continue;
		auto [it, added] = material.inputSpecs.try_emplace(source);
		if (added && !convertSpec(Part(record, source), it->second))
			return false;
		data.vsLayout[i] = reinterpret_cast<ShaderInputSpec*>(it->second.data());
	}
	return true;
}

}

bool convertMaterial(const SectionRecord& record, uint32_t section, NativeMaterial& result) {
	const auto *entry = record.get(section);
	const char *base = entry ? static_cast<const char*>(entry->base()) : nullptr;
	if (!base || entry->size < blobBytes)
		return false;

	NativeMaterial out;
	std::memcpy(&out.blob, base, passesAt);
	for (uint32_t i = 0; i < 16; i++) {
		const uintptr_t source = record.pointerField(section, passesAt + i * 4).value_or(0);
		if (!source)
			continue;
		auto [it, added] = out.passes.try_emplace(source);
		if (added && !convertPass(record, source, out, it->second))
			return false;
		out.blob.subMat4C[i] = &it->second.data;
	}
	result = std::move(out);
	return true;
}

}
