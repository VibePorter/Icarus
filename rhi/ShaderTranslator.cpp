#include "ShaderTranslator.h"
#include <algorithm>
#include <cstring>
#include <optional>
#include "3rdParty/dxbc-spirv/dxbc/dxbc_api.h"
#include "3rdParty/dxbc-spirv/ir/passes/ir_pass_lower_io.h"
#include "3rdParty/dxbc-spirv/spirv/spirv_builder.h"

namespace cdc::rhi {

namespace {

namespace spv = dxbc_spv;

class Mapping : public spv::spirv::ResourceMapping {
public:
	explicit Mapping(uint32_t set) : m_set(set) {}

	spv::spirv::DescriptorBinding mapDescriptor(spv::ir::ScalarType type, uint32_t, uint32_t index) override {
		RegisterKind kind =
			type == spv::ir::ScalarType::eCbv ? RegisterKind::ConstantBuffer :
			type == spv::ir::ScalarType::eSrv ? RegisterKind::Texture :
			type == spv::ir::ScalarType::eSampler ? RegisterKind::Sampler : RegisterKind::Storage;
		const uint32_t binding = BindingOf(kind, index);
		if (std::none_of(registers.begin(), registers.end(), [&](ShaderRegister r) { return r.kind == kind && r.index == index; }))
			registers.push_back({kind, uint8_t(index)});
		return {m_set, binding};
	}
	uint32_t mapPushData(spv::ir::ShaderStageMask) override { return 0; }

	std::vector<ShaderRegister> registers;
private:
	uint32_t m_set;
};

}

TranslatedShader TranslateShader(const void *dxbc, size_t size, uint32_t descriptorSet) {
	spv::dxbc::Converter::Options converter;
	spv::ir::CompileOptions compile;
	compile.bufferIndexing.allowDynamicIndexing = true;
	auto builder = spv::dxbc::compileShaderToLegalizedIr(dxbc, size, converter, compile);
	if (!builder)
		return {};
	{
		spv::ir::LowerIoPass io(*builder);
		io.lowerSampleCountToSpecConstant(0);
	}

	Mapping mapping(descriptorSet);
	spv::spirv::SpirvBuilder::Options options;
	options.includeDebugNames = false;
	options.supportedRoundModesF32 = spv::ir::RoundMode::eNearestEven;
	spv::spirv::SpirvBuilder spirv(*builder, mapping, options);
	spirv.buildSpirvBinary();

	TranslatedShader result{spirv.getSpirvBinary(), std::move(mapping.registers)};
	std::sort(result.registers.begin(), result.registers.end(), [](ShaderRegister a, ShaderRegister b) {
		return BindingOf(a.kind, a.index) < BindingOf(b.kind, b.index);
	});
	return result;
}

// The container is "DXBC", a checksum, 1, the size, the number of chunks and their offsets.
std::vector<ShaderInput> ReadShaderInputs(const void *dxbc, size_t size) {
	auto *bytes = static_cast<const char*>(dxbc);
	auto word = [&](size_t at) {
		uint32_t value = 0;
		if (at <= size && size - at >= 4)
			std::memcpy(&value, bytes + at, 4);
		return value;
	};
	std::vector<ShaderInput> inputs;
	if (size < 32 || std::memcmp(bytes, "DXBC", 4) != 0)
		return inputs;
	for (uint32_t i = 0, chunks = std::min(word(28), 64u); i < chunks; i++) {
		const size_t chunk = word(32 + 4 * i), data = chunk + 8;
		if (chunk >= size || size - chunk < 16 || std::memcmp(bytes + chunk, "ISGN", 4) != 0)
			continue;
		for (uint32_t j = 0, count = std::min(word(data), 64u); j < count; j++) {
			const size_t element = data + 8 + 24 * j, name = data + word(element);
			if (name >= size)
				continue;
			const char *text = bytes + name;
			std::string semantic(text, strnlen(text, size - name));
			if (semantic == "SV_VertexID" || semantic == "SV_InstanceID")
				continue;
			inputs.push_back({std::move(semantic), word(element + 4), word(element + 16), ShaderInput::Type(word(element + 12))});
		}
	}
	return inputs;
}

}
