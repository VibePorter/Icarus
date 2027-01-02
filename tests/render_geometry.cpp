#include "cdcRender/ImmediateGeometry.h"

using namespace cdc;
using rhi::PrimitiveTopology;

constexpr bool matches(uint32_t flags, uint32_t count, bool indices,
                       PrimitiveTopology topology, uint32_t vertices, uint32_t primitives) {
	const auto geometry = DescribeImmediateGeometry(flags, count, indices);
	return geometry.topology == topology && geometry.vertices == vertices &&
	       geometry.primitives == primitives;
}

static_assert(matches(POLYFLAG_TRILIST | POLYFLAG_DOUBLESIDED, 7, false, PrimitiveTopology::TriangleList, 21, 7));
static_assert(matches(POLYFLAG_QUADLIST, 7, false, PrimitiveTopology::TriangleList, 28, 7));
static_assert(matches(POLYFLAG_QUADLIST, 7, true, PrimitiveTopology::TriangleList, 42, 7));
static_assert(matches(POLYFLAG_TRISTRIP, 7, false, PrimitiveTopology::TriangleStrip, 7, 5));
static_assert(matches(POLYFLAG_TRISTRIP, 1, false, PrimitiveTopology::TriangleStrip, 1, 0));
static_assert(matches(POLYFLAG_LINELIST, 7, false, PrimitiveTopology::LineList, 14, 7));

int main() {}
