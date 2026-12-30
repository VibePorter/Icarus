#include "SequencerData.h"
#include <memory>
#include "SectionBlock.h"

namespace cdc {

namespace {

using Graph = SequencerGraph;

struct Reader {
	const SectionRecord& record;
	const uintptr_t start;
	const uint32_t size;
	Graph& out;

	static constexpr uint32_t maxItems = 0x4000;

	bool open(SharedBlock& block, uintptr_t address, uint32_t count, uint32_t stride, uint32_t alignment = 4) const {
		return count <= maxItems && address >= start && address - start <= size &&
			count <= (size - (address - start)) / stride && block.open(record, address, count, stride, alignment);
	}
	// The id of another resource. A pointer to one has its id in the file, which stays there except on x86
	static uint32_t id(const SharedBlock& block, uint32_t offset) {
		const auto *slot = block.at ? block.slot(offset) : nullptr;
		return slot && slot->kind == 2 ? slot->resolved && slot->value < UINT32_MAX ? uint32_t(slot->value) : 0 : block.raw(offset);
	}
	// Calls read(block, offset) for each element of the list at `offset`
	template<class Read> bool list(const SharedBlock& owner, uint32_t offset, uint32_t count, uint32_t stride, Read read) const {
		uintptr_t address;
		SharedBlock block;
		if (!count)
			return true;
		if (!owner.follow(offset, address) || !open(block, address, count, stride))
			return false;
		for (uint32_t i = 0; i < count; i++)
			if (!read(block, i * stride))
				return false;
		return true;
	}
	bool symbol(uintptr_t address, uint32_t& value) const {
		SharedBlock block;
		uint16_t number;
		if (!open(block, address, 1, 2, 2))
			return false;
		std::memcpy(&number, block.start, 2);
		value = number;
		return true;
	}
	bool known(uint32_t index) const { return index < out.instances.size() || index == Graph::none; }

	bool condition(const SharedBlock& owner, uint32_t offset, Graph::Condition& condition) const {
		using C = Graph::Condition;
		uintptr_t address, other;
		if (!owner.follow(offset + 4, address))
			return false;
		condition.kind = owner.raw(offset);
		if (condition.kind == C::Symbol)
			return symbol(address, condition.args[0]);
		uint32_t words = 0;
		switch (condition.kind) {
		case C::Output: words = 1; break;
		case C::Timer: case C::LineEnded: case C::BarkEnded: case C::Graph: words = 2; break;
		case C::Trigger: case C::TalkedTo: case C::Movie: case C::Unit: case C::Cinematic: words = 3; break;
		case C::Variable: words = 4; break;
		default: return true; // these never happen here
		}
		SharedBlock block;
		if (!open(block, address, condition.kind == C::Trigger ? 4 : words, 4))
			return false;
		for (uint32_t i = 0; i < words; i++)
			condition.args[i] = id(block, i * 4);
		switch (condition.kind) {
		case C::Movie:
			condition.args[1] = 0; // a pointer
			return true;
		case C::Trigger:
			condition.args[3] = Graph::none;
			if (!block.follow(12, other))
				return false;
			if (other) {
				SharedBlock index;
				if (!open(index, other, 1, 4))
					return false;
				condition.args[3] = index.raw(0);
			}
			return known(condition.args[0]) && known(condition.args[3]);
		case C::LineEnded: case C::BarkEnded: case C::TalkedTo:
			return known(condition.args[0]);
		case C::Output:
			return condition.args[0] < out.outputs.size();
		case C::Unit:
			return !(condition.args[0] >> 16 & 0xFF || condition.args[2] == Graph::InstanceExists) || known(condition.args[1]);
		case C::Variable:
			return condition.args[0] != 1 || condition.args[1] < out.variables.size();
		}
		return true;
	}

	bool entries(const SharedBlock& owner, uint32_t offset, std::vector<Graph::Enable>& entries) const {
		return list(owner, offset, owner.raw(offset + 4), 8, [&](const SharedBlock& block, uint32_t at) {
			entries.push_back({block.raw(at), block.raw(at + 4)});
			return true; // the runner ignores other nodes
		});
	}

	bool action(const SharedBlock& owner, uint32_t offset, Graph::Action& action) const {
		using A = Graph::Action;
		uintptr_t address;
		if (!owner.follow(offset + 4, address))
			return false;
		action.kind = owner.raw(offset);
		uint32_t words = 0;
		switch (action.kind) {
		case A::Command: case A::Once: words = 1; break;
		case A::Line: case A::EnableEntries: case A::Bark: case A::Cinematic: words = 2; break;
		case A::SetVariable: case A::Graph: case A::Instance: words = 3; break;
		case A::CallScript: case A::Video: words = 4; break;
		default: return true; // without data that is used here
		}
		SharedBlock block;
		if (!open(block, address, words, 4))
			return false;
		for (uint32_t i = 0; i < words; i++)
			action.args[i] = id(block, i * 4);
		switch (action.kind) {
		case A::Video: // after what shows it
			action.args[0] = action.args[3];
			action.args[1] = action.args[2] = action.args[3] = 0;
			return true;
		case A::Line: case A::Bark: case A::Instance:
			return known(action.args[0]);
		case A::EnableEntries:
			return entries(block, 0, action.entries);
		case A::Command:
			return action.args[0] < out.commands.size();
		case A::Graph:
			action.args[2] = 0;
			return action.args[1] != 2 || (block.follow(8, address) && symbol(address, action.args[2]));
		case A::CallScript:
			return action.args[0] < out.functions.size() &&
				list(block, 8, block.raw(12), 0x24, [&](const SharedBlock& block, uint32_t at) {
					Graph::Argument value {block.raw(at), block.raw(at + 4)};
					if (block.start[at + 0x10]) {
						SharedBlock variable;
						uintptr_t address;
						if (!block.follow(at + 0x18, address) || !open(variable, address, 1, 4))
							return false;
						value.isVariable = true;
						value.variable = id(variable, 0);
						value.value = 0;
					}
					action.values.push_back(value);
					return true;
				});
		}
		return true;
	}

	bool node(const SharedBlock& owner, uint32_t offset) const {
		Graph::Node node;
		uintptr_t address, name;
		SharedBlock block, text;
		if (!owner.follow(offset + 4, address) || !owner.follow(offset + 8, name) || !open(text, name, 1, 6, 1))
			return false;
		if (!std::memcmp(text.start, "Entry", 6))
			node.type = Graph::Node::Entry;
		else if (!std::memcmp(text.start, "Action", 6))
			node.type = open(text, name, 1, 7, 1) && !text.start[6] ? Graph::Node::Steps : Graph::Node::Unknown;
		if (!list(owner, offset + 0x14, owner.raw(offset + 0x10), 4, [&](const SharedBlock& pointers, uint32_t at) {
			SharedBlock exit, target;
			uintptr_t address, other;
			if (!pointers.follow(at, address) || !open(exit, address, 1, 0x14) || !exit.follow(0x10, other) || !open(target, other, 1, 8))
				return false;
			Graph::Exit result;
			result.target = exit.raw(4);
			if (node.type == Graph::Node::Steps && !condition(target, 0, result.condition)) // an entry takes its first one
				return false;
			node.exits.push_back(result);
			return true;
		}))
			return false;
		if (node.type == Graph::Node::Entry) {
			if (!open(block, address, 1, 0x18) || !condition(block, 4, node.trigger) || !entries(block, 0xC, node.entries))
				return false;
			node.once = block.start[0x14];
			node.startsDisabled = block.start[0x15];
		} else if (node.type == Graph::Node::Steps) {
			if (!open(block, address, 1, 0xC) || !list(block, 4, block.raw(8), 8, [&](const SharedBlock& block, uint32_t at) {
				node.actions.emplace_back();
				return action(block, at, node.actions.back());
			}))
				return false;
		}
		out.nodes.push_back(std::move(node));
		return true;
	}

	bool read() {
		SharedBlock head;
		if (!open(head, start, 1, 0x68))
			return false;
		out.script = id(head, 4);
		out.hasCooldown = head.start[0x50];
		std::memcpy(&out.cooldown, head.start + 0x54, 4);
		const auto links = [&](uint32_t offset, std::vector<Graph::Link>& links) {
			return list(head, offset, head.raw(offset + 4), 8, [&](const SharedBlock& block, uint32_t at) {
				links.push_back({block.raw(at), block.raw(at + 4)});
				return true;
			});
		};
		return list(head, 0x08, head.raw(0x0C), 16, [&](const SharedBlock& block, uint32_t at) {
			out.functions.push_back(uint16_t(block.raw(at)));
			return true;
		}) && list(head, 0x10, head.raw(0x14), 4, [&](const SharedBlock& block, uint32_t at) {
			out.instances.push_back(block.raw(at));
			return true;
		}) && links(0x30, out.commands) && links(0x38, out.outputs) &&
		list(head, 0x58, head.raw(0x5C), 8, [&](const SharedBlock& block, uint32_t at) {
			out.variables.push_back(block.raw(at + 4));
			return true;
		}) && list(head, 0x64, head.raw(0x60), 24, [&](const SharedBlock& block, uint32_t at) { return node(block, at); });
	}
};

}

bool readSequencer(const SectionRecord& record, uintptr_t address, uint32_t size, SequencerGraph& out) {
	out = {};
	if (Reader{record, address, size, out}.read())
		return true;
	out = {};
	return false;
}

#ifdef ICARUS_NATIVE_RESOURCES
std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, SequencerGraph*) {
	auto graph = std::make_shared<SequencerGraph>();
	if (!readSequencer(record, address, UINT32_MAX, *graph)) // the record knows the size
		return {};
	return graph;
}
#endif

}
