#include <cstddef>
#include <cstring>
#include <type_traits>
#include <utility>
#include "AnimConvert.h"
#include "AnimFragment.h"
#include "cdcResource/BlockCopy.h"

namespace cdc {
namespace {

constexpr uint32_t fragmentBytes = 0x60;
static_assert(offsetof(AnimFragment, mHasSubtractedFrame) == 0x40); // copied as is up to here
constexpr uint32_t maxSegments = std::extent_v<decltype(BoneMap::channelToBoneIndex)>;

struct Table {
	const char *start = nullptr;
	uint64_t size = 0, pos = 0;

	bool find(const SectionRecord& record, uint32_t section, uint32_t site, uint32_t alignment) {
		const uintptr_t address = record.pointerField(section, site).value_or(0);
		if (!address)
			return true;
		const auto at = record.locate(address);
		if (!at || at->offset % alignment)
			return false;
		start = reinterpret_cast<const char*>(address);
		size = at->remaining;
		return true;
	}
	bool has(uint64_t bytes) const { return bytes <= size - pos; }
	bool skip(uint64_t bytes) {
		if (!has(bytes))
			return false;
		pos += bytes;
		return true;
	}
	uint32_t half(uint64_t at) const { return uint8_t(start[pos + at]) | uint8_t(start[pos + at + 1]) << 8; }
	template<class T> T *as() const { return reinterpret_cast<T*>(const_cast<char*>(start)); }
};

// See AnimFragmentNode::DecompressPose
bool checkPose(uint32_t numSegments, Table masks, Table values) {
	if (!masks.skip(2) || !values.skip(4) || !masks.has(numSegments * 2))
		return false;
	for (uint32_t i = 0; i < numSegments; i++, masks.pos += 2)
		for (uint32_t mask = masks.half(0) & 0xFF; mask; mask >>= 1)
			if ((mask & 1) && !values.skip(4))
				return false;
	return true;
}

// See AnimFragmentNode::DecompressFrame
bool checkFrames(uint32_t numSegments, uint32_t numKeys, uint32_t numDecoders, Table masks, Table lengths, Table values) {
	if (!masks.skip(2) || !values.skip(4) || !masks.has(numSegments * 2))
		return false;
	for (uint32_t i = 0; i < numSegments; i++, masks.pos += 2) {
		uint32_t mask = masks.half(0), linear = 0;
		if (mask & 0xF00)
			return true; // not implemented, DecompressFrame stops with an error here
		for (; mask; mask >>= 1) {
			if (!(mask & 1))
				continue;
			if (!lengths.has(2))
				return false;
			const uint32_t mode = lengths.half(0);
			if (mode == 0) { // tabulated
				if (!lengths.has(4) || !values.skip(lengths.half(2) ? 2 * ((numKeys + 1) & ~1u) : 4 * numKeys))
					return false;
				lengths.pos += 4;
			} else if (mode == 1) { // constant
				if (!values.skip(4))
					return false;
				lengths.pos += 2;
			} else if (mode == 2) { // piece-wise linear
				if (!lengths.has(6) || ++linear > numDecoders)
					return false;
				const uint32_t fixedPoint = lengths.half(2), numEntries = lengths.half(4);
				// A start value and one step for each length. The decoder reads on until the lengths reach the key.
				if (numEntries < 2 || !lengths.has(6 + numEntries - 1) ||
					!values.skip(fixedPoint ? 2 * ((numEntries + 1) & ~1u) : 4 * numEntries))
					return false;
				uint32_t covered = 0;
				for (uint32_t j = 0; j < numEntries - 1; j++)
					covered += uint8_t(lengths.start[lengths.pos + 6 + j]);
				if (covered < numKeys - 1 || !lengths.skip(5 + (numEntries | 1)))
					return false;
			}
			// Any other mode means zero. The reference does not advance lengths then.
		}
	}
	return true;
}

}

bool convertAnimFragment(const SectionRecord& record, uint32_t section, AnimFragment& result) {
	const auto *entry = record.get(section);
	if (!entry || !entry->base() || entry->size < fragmentBytes)
		return false;
	const char *payload = static_cast<const char*>(entry->base());

	AnimFragment out {};
	std::memcpy(static_cast<void*>(&out), payload, 0x44);
	out.dword4C = drm::word(payload + 0x4C);

	Table extraLengths, extraData, bones, masks, lengths, values;
	if (!extraLengths.find(record, section, 0x44, 2) || !extraData.find(record, section, 0x48, 4) ||
		!bones.find(record, section, 0x50, 2) || !masks.find(record, section, 0x54, 2) ||
		!lengths.find(record, section, 0x58, 2) || !values.find(record, section, 0x5C, 4))
		return false;
	if (out.mKeyCount < 1 || out.mSegmentCount > maxSegments || !bones.has(out.mSegmentCount * 2))
		return false;
	// Same count as in AnimFragmentNode::EnsureDecoders
	const uint32_t numDecoders = out.mExtraChannelCount ? 7 : 6;
	if (out.mKeyCount == 1 ? !checkPose(out.mSegmentCount, masks, values) :
		!checkFrames(out.mSegmentCount, out.mKeyCount, numDecoders, masks, lengths, values))
		return false;

	out.mExtraChannelLengthPtr = extraLengths.as<uint16_t>();
	out.mExtraChannelDataPtr = extraData.as<float>();
	out.mBoneIDsDataPtr = bones.as<uint16_t>();
	out.mSegKeyListPtr = masks.as<uint16_t>();
	out.mLengthDataPtr = lengths.as<uint16_t>();
	out.mValueDataPtr = values.as<float>();
	result = out;
	return true;
}

dtp::AnimStateGraph *AnimGraphStorage::request(uintptr_t address) {
	auto& native = stateGraphs[address];
	if (!native) {
		native = std::make_unique<StateGraph>();
		pending.emplace_back(address, native.get()); // no recursion, a chain can be long
	}
	return &native->graph;
}

bool AnimGraphStorage::convert(const SectionRecord& record, uintptr_t address, dtp::AnimStateGraph *&result) {
	result = nullptr;
	if (failed)
		return false;
	auto *graph = request(address);
	while (!pending.empty()) {
		const auto [source, native] = pending.back();
		pending.pop_back();
		if (!stateGraph(record, source, *native)) {
			failed = true;
			return false;
		}
	}
	result = graph;
	return true;
}

bool AnimGraphStorage::stateGraph(const SectionRecord& record, uintptr_t address, StateGraph& native) {
	using dtp::AnimStateGraph;
	using Edge = AnimStateGraph::Edge;
	AnimStateGraph& graph = native.graph;
	SectionBlock block;
	if (!block.find(record, address, 1, 0x18))
		return false;
	graph.numStates = block.raw(0x00);
	graph.numEdges = block.raw(0x08);
	graph.primaryOutputIndex = block.word(0x10); // not known to be the index of a state
	graph.doInstantiateSubgraphs = block.start[0x14] != 0;

	if (!forEach(record, block, 0x04, graph.numStates, 0x14, [&](const SectionBlock& block, uint32_t) {
		auto& out = native.states.emplace_back();
		uintptr_t data;
		if (block.raw(4) > AnimStateGraph::AnimPipeOrStateGraph_Empty || !block.pointer(8, data))
			return false;
		COPY_WORDS(AnimStateGraph::State, dword0, type4, 0x00, 0x08);
		COPY_WORDS(AnimStateGraph::State, dwordC, dword10, 0x0C, 0x14);
		out.data = reinterpret_cast<void*>(data);
		if (data && out.type4 == AnimStateGraph::AnimPipeOrStateGraph_StateGraph)
			out.data = request(data);
		if (data && out.type4 == AnimStateGraph::AnimPipeOrStateGraph_AnimPipe) {
			dtp::AnimGraphNode *nodes;
			if (!pipeline(record, data, nodes))
				return false;
			out.data = nodes;
		}
		if (data && out.type4 == AnimStateGraph::AnimPipeOrStateGraph_Fragment) {
			dtp::FragmentNode *node;
			if (!fragment(record, data, node))
				return false;
			out.data = node;
		}
		SectionBlock trigger;
		if (data && (out.type4 == AnimStateGraph::AnimPipeOrStateGraph_TransientState || out.type4 == AnimStateGraph::AnimPipeOrStateGraph_Exit) &&
			!trigger.find(record, data, 1, 2, 2))
			return false;
		return true;
	}))
		return false;

	if (!forEach(record, block, 0x0C, graph.numEdges, 0x38, [&](const SectionBlock& block, uint32_t) {
		auto& out = native.edges.emplace_back();
		auto& groups = native.groups.emplace_back();
		COPY_WORDS(Edge, fromIndex, dword24, 0x00, 0x28);
		out.NumConditionGroups2C = block.raw(0x2C);
		COPY_WORDS(Edge, dword30, id, 0x30, 0x38);
		if (!forEach(record, block, 0x28, out.NumConditionGroups2C, 8, [&](const SectionBlock& block, uint32_t) {
			uintptr_t address;
			if (!block.pointer(0, address))
				return false;
			const uint32_t count = block.raw(4);
			SectionBlock array;
			if (count && !array.find(record, address, count, 0x14))
				return false;
			auto conditions = std::make_unique<dtp::TransitionCondition[]>(count);
			for (uint32_t i = 0; i < count; ++i)
				if (!condition(record, address + i * 0x14, conditions[i]))
					return false;
			groups.push_back({count ? conditions.get() : nullptr, count});
			native.conditions.push_back(std::move(conditions));
			return true;
		}))
			return false;
		out.conditionGroups28 = groups.empty() ? nullptr : groups.data();
		return true;
	}))
		return false;
	graph.states = native.states.empty() ? nullptr : native.states.data();
	graph.edges = native.edges.empty() ? nullptr : native.edges.data();
	return true;
}

bool AnimGraphStorage::pipeline(const SectionRecord& record, uintptr_t address, dtp::AnimGraphNode *&result) {
	using dtp::AnimGraphNode;
	auto& native = pipelines[address];
	if (native) {
		result = &native->graph;
		return true;
	}
	if (pipelineDepth == 64)
		return false;
	struct Nested { // left again on every return
		uint32_t& depth;
		Nested(uint32_t& depth) : depth(++depth) {}
		~Nested() { --depth; }
	} nested(pipelineDepth);
	native = std::make_unique<Pipeline>();
	AnimGraphNode& graph = native->graph;
	SectionBlock block;
	if (!block.find(record, address, 1, 0x1C))
		return false;
	graph.numNodes = block.raw(0x00);
	graph.numEdges = block.raw(0x04);
	graph.numInputs = block.word(0x08);
	graph.numOutputs = block.word(0x0C);
	uintptr_t bindings; // used in place, only those without pointers are known
	SectionBlock table;
	if (block.pointer(0x18, bindings) && bindings && graph.numInputs && table.find(record, bindings, graph.numInputs, sizeof(AnimGraphNode::Binding)))
		graph.bindings = reinterpret_cast<const AnimGraphNode::Binding*>(bindings);

	if (!forEach(record, block, 0x10, graph.numNodes, 0x14, [&](const SectionBlock& block, uint32_t) {
		auto& out = native->nodes.emplace_back();
		uintptr_t data, namedData;
		if (block.raw(4) > AnimGraphNode::NodeTypeEnum_Comment || !block.pointer(0x08, data) || !block.pointer(0x0C, namedData))
			return false;
		COPY_WORDS(AnimGraphNode::Node, dword0, type4, 0x00, 0x08);
		out.data = reinterpret_cast<void*>(data);
		out.namedNodeData = reinterpret_cast<void*>(namedData);
		out.dword10 = block.word(0x10);
		// The data of an embedded node is the graph itself
		if (out.type4 == AnimGraphNode::NodeTypeEnum_EmbeddedState && data)
			out.data = request(data);
		if (out.type4 == AnimGraphNode::NodeTypeEnum_EmbeddedPipe && data) {
			dtp::AnimGraphNode *embedded;
			if (!pipeline(record, data, embedded))
				return false;
			out.data = embedded;
		}
		if (out.type4 != AnimGraphNode::NodeTypeEnum_AnimNode && out.type4 != AnimGraphNode::NodeTypeEnum_CustomNode)
			return true;

		const char *type; // the path of the type of namedNodeData
		if (!block.string(record, 0x08, type) || !type)
			return false;
		SectionBlock setting;
		if (!std::strcmp(type, "dtp\\animnodes\\AutoHosted.dtp") && !setting.find(record, namedData, 1, 4))
			return false;
		if (!std::strcmp(type, "cdc\\dtp\\animnodes\\Fragment.dtp") || !std::strcmp(type, "dtp\\animnodes\\DynamicFragment.dtp")) {
			dtp::FragmentNode *node;
			if (!fragment(record, namedData, node))
				return false;
			out.namedNodeData = node;
		}
		return true;
	}))
		return false;
	if (!forEach(record, block, 0x14, graph.numEdges, 0x18, [&](const SectionBlock& block, uint32_t) {
		auto& out = native->edges.emplace_back();
		COPY_WORDS(AnimGraphNode::Edge, srcNodeIndex, dword14, 0x00, 0x18);
		return true;
	}))
		return false;
	graph.nodes = native->nodes.empty() ? nullptr : native->nodes.data();
	graph.edges = native->edges.empty() ? nullptr : native->edges.data();
	result = &graph;
	return true;
}

// A value or argument that cannot be read stays null, and the condition is not understood.
bool AnimGraphStorage::condition(const SectionRecord& record, uintptr_t address, dtp::TransitionCondition& result) {
	SectionBlock block;
	if (!block.find(record, address, 1, 0x14))
		return false;
	result.type = block.raw(0);
	result.negate = static_cast<uint8_t>(block.start[4]);
	result.numArgs = block.raw(0xC);
	if (result.type <= 2) {
		result.timeComparison = block.raw(8);
		std::memcpy(&result.time, block.start + 0xC, 4);
	}
	if (result.type == 3 || result.type == 4) {
		result.variable = block.raw(8);
		std::memcpy(&result.compare, block.start + 0x10, 4);
	}
	if (result.type != 0xB)
		return true;

	SectionBlock value, call;
	uintptr_t called;
	if (value.find(record, block.address(8), 1, 0x24) && value.pointer(0x20, called) && call.find(record, called, 1, 4)) {
		auto& out = values.emplace_back(std::make_unique<dtp::GameValue>());
		out->type = static_cast<uint8_t>(value.start[0x1F]);
		out->call = reinterpret_cast<const uint32_t*>(called);
		result.value = out.get();
	}

	SectionBlock array;
	const uintptr_t args = block.address(0x10);
	if (!result.numArgs || result.numArgs > 8 || !array.find(record, args, result.numArgs, 8))
		return true;
	auto out = std::make_unique<dtp::ConditionArg[]>(result.numArgs);
	for (uint32_t i = 0; i < result.numArgs; ++i) {
		SectionBlock argument, data;
		if (!argument.find(record, args + i * 8, 1, 8) || !data.find(record, argument.address(4), 1, 0x14))
			return true;
		out[i] = {argument.raw(0), reinterpret_cast<const uint32_t*>(argument.address(4))};
	}
	result.args = out.get();
	arguments.push_back(std::move(out));
	return true;
}

// A set does without its loops if they are malformed
void AnimGraphStorage::loops(const SectionRecord& record, const SectionBlock& set, dtp::MovementSet& out) {
	using Set = dtp::MovementSet;
	const uint32_t kind = set.raw(0x68), count = kind == Set::Directions ? 6 : set.raw(0x6C);
	if ((kind != Set::Directions && kind != Set::Weighted) || !count || count > 64)
		return;
	const bool weighted = kind == Set::Weighted;
	const uint32_t stride = weighted ? 16 : 8;
	SectionBlock list;
	const uintptr_t address = set.address(0x70);
	if (!address || !list.find(record, address, count, stride))
		return;
	std::vector<dtp::MovementLoop> all(count);
	for (uint32_t i = 0; i < count; ++i) {
		const uint32_t at = i * stride + (weighted ? 4 : 0);
		SectionBlock number;
		all[i].unknown0 = weighted ? list.raw(i * stride) : 0;
		all[i].anim.list = list.raw(at);
		if (number.find(record, list.address(at + 4), 1, 2, 2))
			all[i].anim.animation = reinterpret_cast<const uint16_t*>(number.start);
		if (weighted)
			std::memcpy(&all[i].weight, list.start + i * stride + 12, 4);
	}
	out.loopKind = kind;
	out.numLoops = count;
	if (weighted) {
		out.loops = movementLoops.emplace_back(std::move(all)).data();
		return;
	}
	std::vector<dtp::MovementAnim> directions;
	for (const auto& loop : all)
		directions.push_back(loop.anim);
	out.loops = movementDirections.emplace_back(std::move(directions)).data();
}

const dtp::NpcMovement *AnimGraphStorage::movement(const SectionRecord& record, uintptr_t address) {
	SectionBlock block, list;
	uintptr_t sets;
	if (!address || !block.find(record, address, 1, 0x544))
		return nullptr;
	const uint32_t count = block.raw(0x53C);
	if (!count || count > 64 || !block.pointer(0x540, sets) || !list.find(record, sets, count, 0xC0))
		return nullptr;

	auto out = std::make_unique<dtp::MovementSet[]>(count);
	for (uint32_t i = 0; i < count; ++i) {
		SectionBlock set;
		if (!set.find(record, sets + i * 0xC0, 1, 0xC0))
			return nullptr;
		out[i].enabled = static_cast<uint8_t>(set.start[0x64]);
		for (uint32_t c = 0; c < 3; ++c) {
			auto& criterion = out[i].criteria[c];
			const uint32_t at = 0x40 + c * 12;
			criterion.any = static_cast<uint8_t>(set.start[at]);
			criterion.count = set.raw(at + 4);
			if (criterion.any || !criterion.count) {
				criterion.count = 0;
				continue;
			}
			SectionBlock values;
			if (!values.find(record, set.address(at + 8), criterion.count, 4))
				return nullptr;
			criterion.values = reinterpret_cast<const uint32_t*>(values.start);
		}
		auto read = [&](uint32_t at, dtp::MovementAnim& anim) {
			anim.list = set.raw(at);
			SectionBlock number;
			if (number.find(record, set.address(at + 4), 1, 2, 2))
				anim.animation = reinterpret_cast<const uint16_t*>(number.start);
		};
		read(0x8C, out[i].start);
		read(0x9C, out[i].idle);
		loops(record, set, out[i]);
	}
	auto& native = movements.emplace_back(std::make_unique<dtp::NpcMovement>());
	native->numSets = count;
	native->sets = out.get();
#ifdef ICARUS_NATIVE_RESOURCES
	SectionBlock all;
	if (all.find(record, address, 1, 0x6F4)) {
		const auto *slot = all.slot(0x6F0);
		native->settings = slot && slot->kind == 4 ? all.raw(0x6F0) : 0;
	}
#endif
	SectionBlock table;
	uintptr_t slots;
	const uint32_t numSlots = block.raw(0x480);
	static_assert(sizeof(dtp::HostedSlot) == 8);
	if (numSlots && numSlots <= 64 && block.pointer(0x484, slots) && table.find(record, slots, numSlots, 8)) {
		native->numSlots = numSlots; // pairs of numbers, used in place
		native->slots = reinterpret_cast<const dtp::HostedSlot*>(slots);
	}
	movementSets.push_back(std::move(out));
	return native.get();
}

namespace {
}

uint32_t countBones(const SectionRecord& record, uintptr_t model) {
	SharedBlock block, list;
	uintptr_t segments;
	if (!block.open(record, model, 1, 0x74) || !block.follow(0x68, segments))
		return 0;
	if (!segments)
		return block.raw(4);
	return list.open(record, segments, 1, 8) ? list.raw(0) : 0;
}

bool convertBoneSets(const SectionRecord& record, uintptr_t base, uint32_t numBones, BoneSets& out) { // 0x5A5758
	static_assert(sizeof(BoneSet) == 8);
	out = {};
	SharedBlock data, sets;
	uintptr_t address;
	if (!data.open(record, base, 1, 0xA8))
		return false;
	const uint32_t count = data.raw(0xA0);
	if (!count)
		return true;
	if (count > BoneSets::count || !numBones || numBones > INT16_MAX || !data.follow(0xA4, address) || !sets.open(record, address, count, 12))
		return false;
	std::vector<const BoneSet*> table(BoneSets::count);
	std::vector<std::vector<BoneSet>> lists;
	std::vector<float> weights;
	for (uint32_t i = 0; i < count; ++i) {
		const uint16_t number = static_cast<uint16_t>(sets.raw(i * 12));
		const uint32_t numRanges = sets.raw(i * 12 + 4);
		SharedBlock ranges;
		uintptr_t list;
		if (number >= BoneSets::count || numRanges > 0x10000 || !sets.follow(i * 12 + 8, list) ||
			(numRanges && !ranges.open(record, list, numRanges, 8)))
			return false;
		weights.assign(numBones, 0.f);
		for (uint32_t n = 0; n < numRanges; ++n) {
			float weight;
			std::memcpy(&weight, ranges.start + n * 8, 4);
			uint8_t first = ranges.start[n * 8 + 4], last = ranges.start[n * 8 + 6];
			if (first > last)
				std::swap(first, last);
			for (uint32_t bone = first; bone <= last && bone < numBones; ++bone)
				weights[bone] = weight;
		}
		auto& runs = lists.emplace_back();
		for (uint32_t bone = 0; bone < numBones; ++bone) {
			const auto at = static_cast<int16_t>(bone);
			if (runs.empty() || weights[bone] != runs.back().weight)
				runs.push_back({weights[bone], at, at});
			runs.back().lastBone = at;
		}
		runs.push_back({0.f, -1, -1});
		table[number] = runs.data(); // stays there when `lists` grows
	}
	out.lists = std::move(lists);
	out.table = std::move(table);
	return true;
}

const dtp::AnimLibrary *AnimGraphStorage::library(const SectionRecord& record, uintptr_t address) {
	SectionBlock header, entries;
	uintptr_t list;
	if (!address || !header.find(record, address, 1, 8) || !header.pointer(0, list))
		return nullptr;
	const uint16_t count = static_cast<uint16_t>(header.raw(4));
	static_assert(sizeof(dtp::AnimEntry) == 12);
	if (!count || !entries.find(record, list, count, sizeof(dtp::AnimEntry)))
		return nullptr;
	auto& native = libraries.emplace_back(std::make_unique<dtp::AnimLibrary>());
	native->animations = reinterpret_cast<const dtp::AnimEntry*>(list);
	native->count = count;
	return native.get();
}

const dtp::AnimRandomSet *AnimGraphStorage::randomSets(const SectionRecord& record, uintptr_t address, uint32_t count) {
	SectionBlock table;
	if (!address || !count || !table.find(record, address, count, 8))
		return nullptr;
	auto out = std::make_unique<dtp::AnimRandomSet[]>(count);
	std::vector<std::unique_ptr<dtp::AnimRandomEntry[]>> all;
	for (uint32_t i = 0; i < count; ++i) {
		SectionBlock set, list;
		uintptr_t entries;
		if (!set.find(record, address + i * 8, 1, 8) || !set.pointer(4, entries))
			return nullptr;
		const uint32_t size = set.raw(0);
		if (!size)
			continue;
		if (!list.find(record, entries, size, 12))
			return nullptr;
		auto native = std::make_unique<dtp::AnimRandomEntry[]>(size);
		for (uint32_t e = 0; e < size; ++e) {
			SectionBlock entry, number;
			if (!entry.find(record, entries + e * 12, 1, 12))
				return nullptr;
			native[e].list = static_cast<uint16_t>(entry.raw(0));
			std::memcpy(&native[e].weight, entry.start + 8, 4);
			if (number.find(record, entry.address(4), 1, 2, 2))
				native[e].animation = reinterpret_cast<const uint16_t*>(number.start);
		}
		out[i] = {size, native.get()};
		all.push_back(std::move(native));
	}
	for (auto& entries : all)
		setEntries.push_back(std::move(entries));
	return sets.emplace_back(std::move(out)).get();
}

// Tune data begins with the family of the object
static bool ofFamily(const SectionRecord& record, uintptr_t address, uint32_t family, uint32_t size, SectionBlock& block) {
	return address && block.find(record, address, 1, size) && (block.raw(4) & 0xFFFF) == 0xB00B && block.raw(0) >> 16 == family;
}

const dtp::AnimDelays *AnimGraphStorage::delays(const SectionRecord& record, uintptr_t tuneData) {
	SectionBlock block, table;
	uintptr_t entries;
	if (!ofFamily(record, tuneData, 0x5A, 0x10, block) || !block.pointer(0xC, entries))
		return nullptr;
	const uint32_t count = block.raw(8);
	if (!count || !table.find(record, entries, count, sizeof(dtp::AnimDelay)))
		return nullptr;
	// Without the sounds they contain no pointers, so they are used in place.
	return delayTables.emplace_back(std::make_unique<dtp::AnimDelays>(
		dtp::AnimDelays {count, reinterpret_cast<const dtp::AnimDelay*>(entries)})).get();
}

const dtp::AnimIdle *AnimGraphStorage::idle(const SectionRecord& record, uintptr_t tuneData) {
	SectionBlock block, number;
	if (!ofFamily(record, tuneData, 0x55, 0x70, block) || !number.find(record, block.address(0x6C), 1, 2, 2))
		return nullptr;
	return idles.emplace_back(std::make_unique<dtp::AnimIdle>(
		dtp::AnimIdle {static_cast<uint16_t>(block.raw(0x68)), reinterpret_cast<const uint16_t*>(number.start)})).get();
}

bool AnimGraphStorage::fragment(const SectionRecord& record, uintptr_t address, dtp::FragmentNode *&result) {
	auto& native = fragments[address];
	if (!native) {
		native = std::make_unique<dtp::FragmentNode>();
		dtp::FragmentNode& out = *native;
		SectionBlock block;
		if (!block.find(record, address, 1, 0x30))
			return false;
		COPY_WORDS(dtp::FragmentNode, extIndex, m_playspeed, 0x00, 0x10);
		COPY_WORDS(dtp::FragmentNode, m_loopTriggerCount, dynamicSlot, 0x18, 0x30);
		// Triggers contain no pointers, so they are used in place.
		auto triggers = [&](uint32_t offset, uint32_t count, const int16_t *&result) {
			uintptr_t address;
			SectionBlock array;
			if (!block.pointer(offset, address) || (count && !array.find(record, address, count, 2, 2)))
				return false;
			result = reinterpret_cast<const int16_t*>(address);
			return true;
		};
		if (!triggers(0x10, out.m_loopTriggerCount, out.m_loopTriggers) ||
			!triggers(0x14, out.m_endTriggerCount, out.m_endTriggers))
			return false;
	}
	result = native.get();
	return true;
}

}
