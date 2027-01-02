#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cdc::rhi {

// What a shader register becomes: all kinds of one shader share a descriptor set, each from its own number on.
enum class RegisterKind : uint8_t { ConstantBuffer, Texture, Sampler, Storage };

constexpr uint32_t kConstantBuffers = 14, kTextures = 128, kSamplers = 16, kStorages = 8; // registers of each kind
constexpr uint32_t kFirstTexture = kConstantBuffers;
constexpr uint32_t kFirstSampler = kFirstTexture + kTextures;
constexpr uint32_t kFirstStorage = kFirstSampler + kSamplers;

constexpr uint32_t BindingOf(RegisterKind kind, uint32_t index) {
	return index + (
		kind == RegisterKind::Texture ? kFirstTexture :
		kind == RegisterKind::Sampler ? kFirstSampler :
		kind == RegisterKind::Storage ? kFirstStorage : 0);
}

struct ShaderRegister {
	RegisterKind kind;
	uint8_t index;
};

struct TranslatedShader {
	std::vector<uint32_t> spirv; // empty if it can't be translated
	std::vector<ShaderRegister> registers; // that the shader uses, ordered by binding
};

// Translates DXBC, what DX11 takes, to SPIR-V 1.6 for Vulkan 1.3. The entry point is "main".
TranslatedShader TranslateShader(const void *dxbc, size_t size, uint32_t descriptorSet);

struct ShaderInput {
	std::string semantic;
	uint32_t index;
	uint32_t location; // the same in SPIR-V
	enum Type : uint32_t { Uint = 1, Sint = 2, Float = 3 } type;
};

// The vertex attributes a vertex shader reads, without those that the system generates.
std::vector<ShaderInput> ReadShaderInputs(const void *dxbc, size_t size);

}
