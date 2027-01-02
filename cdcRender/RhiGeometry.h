#pragma once
#include <cstdint>

namespace cdc::rhi {

enum class PrimitiveTopology : uint8_t {
	TriangleList,
	TriangleStrip,
	LineList,
};

}
