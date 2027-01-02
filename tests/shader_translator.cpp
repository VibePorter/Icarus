#include "rhi/ShaderTranslator.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace rhi = cdc::rhi;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

// Translates every DX11 shader of the engine's own file, which the working directory has.

static uint32_t word(const std::vector<char>& file, size_t at) {
    uint32_t value = 0;
    if (at + 4 <= file.size()) std::memcpy(&value, file.data() + at, 4);
    return value;
}

static bool uses(const rhi::TranslatedShader& shader, rhi::RegisterKind kind, uint32_t index) {
    for (auto r : shader.registers)
        if (r.kind == kind && r.index == index) return true;
    return false;
}

int main() {
    std::ifstream stream("DXHRDC.shad", std::ios::binary);
    const std::vector<char> file{std::istreambuf_iterator<char>(stream), {}};
    CHECK(!file.empty());

    uint32_t count = 0;
    for (size_t at = 0; at + 32 < file.size(); ++at) {
        if (std::memcmp(file.data() + at, "DXBC", 4) != 0 || word(file, at + 20) != 1) continue;
        const uint32_t size = word(file, at + 24);
        CHECK(size >= 32 && size <= file.size() - at);
        const auto shader = rhi::TranslateShader(file.data() + at, size, 1);
        CHECK(shader.spirv.size() > 5 && shader.spirv[0] == 0x07230203 && shader.spirv[1] == 0x10600);
        for (size_t i = 1; i < shader.registers.size(); ++i) {
            auto a = shader.registers[i - 1], b = shader.registers[i];
            CHECK(rhi::BindingOf(a.kind, a.index) < rhi::BindingOf(b.kind, b.index));
        }
        ++count;
        at += size - 1;
    }
    std::printf("%u shaders\n", count);
    CHECK(count > 30);

    // Each is a table: its size, a type, and where the shaders are. They have 16 bytes before them.
    auto builtin = [&](uint32_t table) { return table + word(file, table + 8) + 16; };

    // The pixel shader that copies an image reads one with a sampler
    const uint32_t copy = builtin(0x2ca90);
    const auto pixel = rhi::TranslateShader(file.data() + copy, word(file, copy + 24), 1);
    CHECK(uses(pixel, rhi::RegisterKind::Texture, 0));
    CHECK(uses(pixel, rhi::RegisterKind::Sampler, 0));
    CHECK(!uses(pixel, rhi::RegisterKind::Storage, 0));

    // The blur writes its image
    const uint32_t blur = builtin(0x14910);
    CHECK(uses(rhi::TranslateShader(file.data() + blur, word(file, blur + 24), 0), rhi::RegisterKind::Storage, 0));

    // The 2D one takes a position, a colour and a texture coordinate
    const uint32_t simple = builtin(0x2ed40);
    const auto inputs = rhi::ReadShaderInputs(file.data() + simple, word(file, simple + 24));
    for (auto& input : inputs)
        std::printf("%s%u at %u, type %u\n", input.semantic.c_str(), input.index, input.location, uint32_t(input.type));
    CHECK(inputs.size() == 3 && inputs[0].type == rhi::ShaderInput::Float);

    // Broken data gives nothing
    CHECK(rhi::ReadShaderInputs("DXBC", 4).empty());
    std::vector<char> broken(file.begin() + simple, file.begin() + simple + word(file, simple + 24));
    broken.resize(64);
    CHECK(rhi::TranslateShader(broken.data(), broken.size(), 0).spirv.empty());
    CHECK(rhi::ReadShaderInputs(broken.data(), broken.size()).empty());
}
