#pragma once
#include "RhiGeometry.h"
#include "Types.h"

namespace cdc {

struct ImmediateGeometry {
	rhi::PrimitiveTopology topology;
	uint32_t vertices;
	uint32_t primitives;
};

// Translate the engine's packed flags at the immediate drawing boundary.
// A quad list uses triangles at submission. The legacy input has four
// vertices per quad when the backend supplies indices, or six source entries
// per quad when the caller provides them. A strip is specified in vertices.
constexpr ImmediateGeometry DescribeImmediateGeometry(uint32_t flags, uint32_t count, bool sourceIndices) {
	switch (flags & POLYFLAG_PRIMTYPE) {
	case POLYFLAG_QUADLIST:
		return {rhi::PrimitiveTopology::TriangleList, count * (sourceIndices ? 6u : 4u), count};
	case POLYFLAG_TRISTRIP:
		return {rhi::PrimitiveTopology::TriangleStrip, count, count >= 2 ? count - 2 : 0};
	case POLYFLAG_LINELIST:
		return {rhi::PrimitiveTopology::LineList, count * 2, count};
	default:
		return {rhi::PrimitiveTopology::TriangleList, count * 3, count};
	}
}

}
