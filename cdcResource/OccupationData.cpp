#include "OccupationData.h"
#include <cstring>
#include <memory>
#include "GraphReader.h"

namespace cdc {

bool readOccupation(const SectionRecord& record, uintptr_t address, uint32_t size, Occupation& out) {
	out = {};
	const GraphReader reader {record, address, size};
	SharedBlock head;
	if (!reader.open(head, address, 1, 0x40))
		return false;
	Occupation graph;
	graph.object = head.raw(0) & 0xFFFF; // those for anchors have another bit, whose meaning is not known
	graph.start = head.raw(0x2C);
	graph.end = head.raw(0x30);
	const uint32_t numStates = head.raw(0x1C);
	if (graph.start >= numStates)
		return false;
	const bool good = reader.list(head, 0x20, numStates, 0x48, [&](const SharedBlock& block, uint32_t at) {
		Occupation::State& state = graph.states.emplace_back();
		state.kind = block.raw(at);
		if (state.kind == Occupation::Animation) {
			std::memcpy(&state.animation, block.start + at + 6, 2);
			std::memcpy(&state.otherAnimation, block.start + at + 8, 2);
		}
		state.firstExit = uint32_t(graph.exits.size());
		state.numExits = block.raw(at + 0x40);
		return state.numExits <= GraphReader::maxItems - state.firstExit &&
			reader.list(block, at + 0x44, state.numExits, 4, [&](const SharedBlock& pointers, uint32_t entry) {
				uintptr_t to;
				SharedBlock exit;
				if (!pointers.follow(entry, to) || !reader.open(exit, to, 1, 0x20))
					return false;
				const uint32_t weight = exit.raw(0xC);
				float blend;
				std::memcpy(&blend, exit.start + 0x14, 4);
				// What nobody set has a mark that is a negative number
				graph.exits.push_back({exit.raw(4), int32_t(weight), blend > 0.f && blend < 1e4f ? blend : 0.f});
				return graph.exits.back().target < numStates;
			});
	});
	if (!good)
		return false;
	out = std::move(graph);
	return true;
}

#ifdef ICARUS_NATIVE_RESOURCES
std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, Occupation*) {
	auto graph = std::make_shared<Occupation>();
	if (!readOccupation(record, address, UINT32_MAX, *graph)) // the record knows the size
		return {};
	return graph;
}
#endif

}
