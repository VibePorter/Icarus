#include "Rhi.h"

namespace cdc::rhi {

bool IsDepth(Format format) {
	switch (format) {
	case Format::D32Float: case Format::D24S8Typeless: case Format::D24S8: case Format::D16Typeless: case Format::D16:
		return true;
	default:
		return false;
	}
}

static uint32_t blockBytes(Format format) { // zero if it isn't compressed
	switch (format) {
	case Format::BC1Unorm: case Format::BC1UnormSrgb: case Format::BC4Unorm:
		return 8;
	case Format::BC2Unorm: case Format::BC2UnormSrgb: case Format::BC3Unorm: case Format::BC3UnormSrgb: case Format::BC5Unorm:
		return 16;
	default:
		return 0;
	}
}

static uint32_t texelBytes(Format format) {
	switch (format) {
	case Format::RGBA32Float: case Format::RGBA32Uint:
		return 16;
	case Format::RGB32Float:
		return 12;
	case Format::RGBA16Float: case Format::RGBA16Unorm: case Format::RGBA16Uint: case Format::RGBA16Snorm:
	case Format::RGBA16Sint: case Format::RG32Float:
		return 8;
	case Format::RGB10A2Unorm: case Format::RGB10A2Uint: case Format::RG11B10Float:
	case Format::RGBA8Unorm: case Format::RGBA8UnormSrgb: case Format::RGBA8Uint: case Format::RGBA8Snorm:
	case Format::RG16Float: case Format::RG16Unorm: case Format::RG16Uint: case Format::RG16Snorm: case Format::RG16Sint:
	case Format::R32Float: case Format::R32Uint: case Format::BGRA8Unorm: case Format::BGRA8UnormSrgb:
		return 4;
	case Format::RG8Unorm: case Format::RG8Uint: case Format::R16Float: case Format::R16Unorm: case Format::R16Uint:
	case Format::B5G6R5Unorm: case Format::B5G5R5A1Unorm:
		return 2;
	case Format::R8Unorm: case Format::R8Uint: case Format::A8Unorm:
		return 1;
	default:
		return 0;
	}
}

uint32_t RowBytes(Format format, uint32_t width) {
	const uint32_t block = blockBytes(format);
	return block ? (width + 3) / 4 * block : width * texelBytes(format);
}

uint32_t RowCount(Format format, uint32_t height) {
	return blockBytes(format) ? (height + 3) / 4 : height;
}

}
