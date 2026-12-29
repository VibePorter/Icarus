#include <type_traits>
#include "ActiveSetConvert.h"
#include "cdc/dtp/postprocessing.h"
#include "cdcResource/SectionBlock.h"

namespace cdc {

static_assert(sizeof(dtp::PPVariableUnk2Link) == 0x20); // borrowed

bool convertActiveSet(const SectionRecord& record, uintptr_t address, dtp::PPActiveSet& out) {
	SectionBlock block;
	const char *name;
	if (!block.find(record, address, 1, 0x58) || !block.string(record, 0x00, name))
		return false;
	out = {};
	out.name = const_cast<char*>(name);
	// varPassTex is not converted. The engine uses PPManager::fallbackVarPassTex instead.

	auto list = [&](uint32_t offset, uint32_t stride, uint32_t& count, auto *&items) {
		uintptr_t start;
		SectionBlock array;
		count = block.raw(offset);
		if (!block.pointer(offset + 4, start) || (count && !array.find(record, start, count, stride)))
			return false;
		items = reinterpret_cast<std::remove_reference_t<decltype(items)>>(start);
		return true;
	};
	out.dword18 = block.word(0x18);
	out.dword1C = block.opaque<void>(0x1C);
	out.dword20 = block.word(0x20);
	out.dword24 = block.opaque<void>(0x24);
	out.dword50 = block.word(0x50);
	std::memcpy(&out.float54, block.start + 0x54, 4);
	return list(0x08, sizeof(dtp::PPVariableUnk2Link), out.numLinks, out.links) &&
		list(0x10, 4, out.alwaysActivePassCount, out.alwaysActivePassIndices) &&
		list(0x28, 4, out.dof1PassCount, out.dof1PassIndices) &&
		list(0x30, 4, out.dof2PassCount, out.dof2PassIndices) &&
		list(0x38, 4, out.antialiasPassCount, out.antialiasPassIndices) &&
		list(0x40, 4, out.antialias2PassCount, out.antialias2PassIndices) &&
		list(0x48, 4, out.neverActivePassCount, out.neverActivePassIndices);
}

}
