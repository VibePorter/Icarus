#include "SequencerData.h"
#include <memory>
#include "GraphReader.h"

namespace cdc {

namespace {

using Graph = SequencerGraph;

struct Reader : GraphReader {
	Graph& out;
	SharedBlock head {};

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
		case C::Reaction: words = 1; break;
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
		case C::Reaction:
			return condition.args[0] < out.reactions.size();
		case C::Cinematic:
			return condition.args[0] < out.cinematics.size();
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
		case A::Line: case A::EnableEntries: case A::Bark: case A::Briefing:
		case A::Person: case A::Player: case A::Screen: words = 2; break;
		case A::SetVariable: case A::Graph: case A::Instance: case A::Cinematic: words = 3; break;
		case A::CallScript: case A::Video: case A::Route: words = 4; break;
		default: return true; // without data that is used here
		}
		SharedBlock block;
		if (!open(block, address, words, 4))
			return false;
		for (uint32_t i = 0; i < words; i++)
			action.args[i] = id(block, i * 4);
		switch (action.kind) {
		case A::Route: { // 0x6D9F20
			const uint32_t list = action.args[2], index = action.args[3];
			action.args[2] = action.args[3] = Graph::none;
			SharedBlock entry;
			if (index != Graph::none && list <= 1) {
				const uint32_t offset = list ? 0x28 : 0x18, stride = list ? 8 : 4;
				if (index >= head.raw(offset + 4) || !head.follow(offset, address) || !open(entry, address, index + 1, stride))
					return false;
				action.args[2] = entry.raw(index * stride);
				if (list)
					action.args[3] = entry.raw(index * stride + 4);
			}
			return known(action.args[0]);
		}
		case A::Video: // after what shows it
			action.args[0] = action.args[3];
			action.args[1] = action.args[2] = action.args[3] = 0;
			return true;
		case A::Person:
			if (action.args[1] == 0) { // 0x6DA8D7
				SharedBlock target;
				if (!block.follow(8, address) || !open(target, address, 2, 4))
					return false;
				action.args[2] = target.start[0] ? A::ThePlayer : target.raw(4);
				if (action.args[2] != A::ThePlayer && !known(action.args[2]))
					return false;
			}
			return known(action.args[0]);
		case A::Line: case A::Bark: case A::Instance:
			return known(action.args[0]);
		case A::Player:
			return action.args[0] != A::MoveTo || known(action.args[1]);
		case A::Screen:
			if (action.args[0] == A::Fade) {
				if (!open(block, address, 3, 4))
					return false;
				action.args[2] = block.raw(8);
			}
			return true;
		case A::EnableEntries:
			return entries(block, 0, action.entries);
		case A::Command:
			return action.args[0] < out.commands.size();
		case A::Cinematic:
			return action.args[0] < out.cinematics.size() && (action.args[1] != 5 || known(action.args[2]));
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
		}) && links(0x30, out.commands) && links(0x38, out.reactions) &&
		list(head, 0x40, head.raw(0x44), 8, [&](const SharedBlock& block, uint32_t at) {
			out.cinematics.push_back({block.raw(at), uint16_t(block.raw(at + 4))});
			return true;
		}) &&
		list(head, 0x58, head.raw(0x5C), 8, [&](const SharedBlock& block, uint32_t at) {
			out.variables.push_back(block.raw(at + 4));
			return true;
		}) && list(head, 0x64, head.raw(0x60), 24, [&](const SharedBlock& block, uint32_t at) { return node(block, at); });
	}
};

}

bool readSequencer(const SectionRecord& record, uintptr_t address, uint32_t size, SequencerGraph& out) {
	out = {};
	if (Reader{{record, address, size}, out}.read())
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
