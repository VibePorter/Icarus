#include "ConversationData.h"
#include <memory>
#include "GraphReader.h"

namespace cdc {

namespace {

struct Reader : GraphReader {
	Conversation& out;

	using Node = Conversation::Node;

	bool text(const SharedBlock& owner, uint32_t offset, std::string& value) const {
		uintptr_t address;
		SharedBlock block;
		if (!owner.follow(offset, address))
			return false;
		for (value.clear(); value.size() < 64; value += *block.start) {
			if (!open(block, address + value.size(), 1, 1, 1))
				return false;
			if (!*block.start)
				return true;
		}
		return false;
	}
	static float number(const SharedBlock& block, uint32_t offset) {
		float value;
		std::memcpy(&value, block.start + offset, 4);
		return value;
	}

	bool query(const SharedBlock& owner, uint32_t offset, Conversation::Query& query) const {
		query.kind = owner.raw(offset);
		query.then = owner.raw(offset + 8);
		uintptr_t address;
		SharedBlock block;
		if (query.kind != Conversation::Query::Objective)
			return true;
		if (!owner.follow(offset + 4, address) || !open(block, address, 3, 4))
			return false;
		for (uint32_t i = 0; i < 3; i++)
			query.args[i] = id(block, i * 4);
		return true;
	}

	bool queries(const SharedBlock& owner, std::vector<Conversation::Query>& out) const {
		return list(owner, 0, owner.raw(4), 16, [&](const SharedBlock& block, uint32_t at) { return query(block, at, out.emplace_back()); });
	}

	bool option(const SharedBlock& value, Conversation::Option& option) const {
		using Option = Conversation::Option;
		uintptr_t address;
		SharedBlock block;
		option.place = value.raw(0);
		std::memcpy(&option.label, value.start + 4, 2);
		std::memcpy(&option.text, value.start + 6, 2);
		option.condition = value.raw(0x10);
		if (!value.follow(8, address) || (address && !text(value, 8, option.name)))
			return false;
		if (option.condition != Option::Returns && option.condition != Option::Fits)
			return true;
		if (!value.follow(0x14, address))
			return false;
		if (option.condition == Option::Fits)
			return open(block, address, 1, 8) && queries(block, option.queries);
		if (!open(block, address, 1, 0x10))
			return false;
		if (!block.raw(0xC)) // none in retail has arguments
			option.function = block.raw(4);
		return option.function == Conversation::none || option.function < out.functions.size();
	}

	bool action(const SharedBlock& owner, uint32_t offset, Conversation::Action& action) const {
		using A = Conversation::Action;
		action.kind = owner.raw(offset);
		const uint32_t words = action.kind == A::Graph || action.kind == A::SetVariable ? 3 : action.kind == A::Briefing ? 2 : 0;
		uintptr_t address;
		SharedBlock block;
		if (!words)
			return true;
		if (!owner.follow(offset + 4, address) || !open(block, address, words, 4))
			return false;
		for (uint32_t i = 0; i < words; i++)
			action.args[i] = id(block, i * 4);
		if (action.kind != A::Graph)
			return true;
		action.args[2] = 0;
		return action.args[1] != 2 || (block.follow(8, address) && symbol(address, action.args[2]));
	}

	bool data(uintptr_t address, Node& node) const {
		SharedBlock block;
		switch (node.type) {
		case Node::Line:
			if (!open(block, address, 1, 0x14))
				return false;
			node.line.speaker = id(block, 0);
			node.line.delay = number(block, 8);
			node.line.sound = id(block, 0xC);
			std::memcpy(&node.line.text, block.start + 0x10, 2);
			return true;
		case Node::Speech: {
			if (node.name != "Animation") {
				if (!open(block, address, 1, 4))
					return false;
				node.line.sound = id(block, 0);
				return true;
			}
			if (!open(block, address, 1, 0x18))
				return false;
			node.line.isBark = block.raw(0) >> 16 != 1;
			node.line.waits = block.raw(0xC) != 4;
			if (node.line.isBark)
				return true;
			SharedBlock said;
			if (!block.follow(4, address) || !open(said, address, 1, 8))
				return false;
			node.line.sound = id(said, 0);
			node.line.hasAnimation = id(said, 4) != 0;
			return true;
		}
		case Node::Delay:
			if (!open(block, address, 1, 4))
				return false;
			node.delay = number(block, 0);
			return true;
		case Node::Query:
			return open(block, address, 1, 8) && queries(block, node.queries);
		case Node::Actions:
			return open(block, address, 1, 8) && list(block, 0, block.raw(4), 8, [&](const SharedBlock& block, uint32_t at) {
				return action(block, at, node.actions.emplace_back());
			});
		case Node::Call:
			if (!open(block, address, 1, 0x14))
				return false;
			node.function = block.raw(4);
			node.numArguments = block.raw(0x10);
			return node.function == Conversation::none || node.function < out.functions.size(); // two in retail have none
		case Node::SmartScript:
			if (!open(block, address, 1, 0x20))
				return false;
			node.variableType = block.raw(0);
			node.variable = uint8_t(block.raw(0x1C)) ? 0 : id(block, 0xC); // the record of a smartscript, see NativeInit.h
			return true;
		default:
			return true;
		}
	}

	bool exit(const SharedBlock& pointers, uint32_t offset, Node& node) const {
		uintptr_t address;
		SharedBlock block, value;
		if (!pointers.follow(offset, address) || !open(block, address, 1, 0x14) || !block.follow(0x10, address))
			return false;
		Conversation::Exit exit;
		exit.target = block.raw(4);
		// Only these are compared. The words of others can be pointers
		if (node.type == Node::Query || node.type == Node::Actions || node.type == Node::Call) {
			if (!open(value, address, node.type == Node::Query ? 2 : 1, 4))
				return false;
			exit.value = value.raw(0);
			exit.second = node.type == Node::Query ? value.raw(4) : 0;
		}
		if (node.type == Node::SmartScript && (!open(value, address, 1, 8) ||
			!list(value, 0, value.raw(4), 16, [&](const SharedBlock& block, uint32_t at) {
				exit.tests.push_back({block.raw(at), block.raw(at + 8), block.raw(at + 12)});
				return true;
			})))
			return false;
		if (node.type == Node::Choice) {
			if (!open(value, address, 1, 0x18))
				return false;
			if (!option(value, exit.option))
				return false;
		}
		node.exits.push_back(std::move(exit));
		return true;
	}

	bool node(const SharedBlock& owner, uint32_t offset) const {
		static constexpr struct { const char *name; Node::Type type; } types[] {
			{"Line", Node::Line}, {"Delay", Node::Delay}, {"Random", Node::Random},
			{"Query", Node::Query}, {"Actions", Node::Actions}, {"Call Function", Node::Call},
			{"SmartScript", Node::SmartScript}, {"Choice", Node::Choice},
			{"Animation", Node::Speech}, {"Player", Node::Speech}, {"Sound", Node::Speech},
			{"Camera Track", Node::Shown}, {"Set Emotion", Node::Shown}, {"Personality", Node::Shown},
		};
		Node node;
		uintptr_t address;
		if (!text(owner, offset + 0xC, node.name))
			return false;
		for (auto& type : types)
			if (node.name == type.name)
				node.type = type.type;
		if (node.type == Node::Speech) { // 0x6C6640. The other two have the same class, 0x6CA160
			const uint32_t role = owner.raw(offset + 0x1C);
			node.line.byPlayer = node.name != "Animation" || owner.raw(offset + 0x14) == 1;
			node.line.role = role == Conversation::none ? 0 : role;
		}
		if (!owner.follow(offset + 8, address) || !data(address, node) ||
			!list(owner, offset + 0x24, owner.raw(offset + 0x20), 4, [&](const SharedBlock& pointers, uint32_t at) { return exit(pointers, at, node); }))
			return false;
		out.nodes.push_back(std::move(node));
		return true;
	}

	bool read() {
		SharedBlock head, block;
		uintptr_t address;
		if (!open(head, start, 1, 0xC) || !head.follow(8, address) || !open(block, address, 1, 0x74))
			return false;
		std::memcpy(&out.symbol, head.start, 2);
		out.kind = head.raw(4);
		out.script = id(block, 0xC);
		if (out.kind == Conversation::Briefing) {
			std::memcpy(&out.number, block.start + 0x72, 2);
			out.first = block.raw(0x50);
		} else {
			out.first = block.raw(0x70);
		}
		return list(block, 0x10, block.raw(0x14), 16, [&](const SharedBlock& block, uint32_t at) {
			out.functions.push_back({uint16_t(block.raw(at)), block.raw(at + 4)});
			return true;
		}) && list(block, 0x64, block.raw(0x60), 0x2C, [&](const SharedBlock& block, uint32_t at) { return node(block, at); });
	}
};

}

bool readConversation(const SectionRecord& record, uintptr_t address, uint32_t size, Conversation& out) {
	out = {};
	if (Reader{{record, address, size}, out}.read())
		return true;
	out = {};
	return false;
}

bool readTalk(const SectionRecord& record, uintptr_t address, TalkData& out) { // 0x6B9BB0
	constexpr uint32_t mostPeople = 32;
	SectionBlock block, list;
	uintptr_t people;
	out = {};
	if (!block.find(record, address, 1, 0x18))
		return false;
	const auto *slot = block.slot(0);
	const uint32_t count = block.raw(0x14);
	out.conversation = slot && slot->kind == 2 ? block.word(0) : block.raw(0);
	if (!count)
		return true;
	if (count > mostPeople || !block.pointer(0x10, people) || !people || !list.find(record, people, count, 8))
		return false;
	for (uint32_t i = 0; i < count; i++)
		out.people.push_back({list.raw(i * 8), list.raw(i * 8 + 4)});
	return true;
}

#ifdef ICARUS_NATIVE_RESOURCES
std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, Conversation*) {
	auto conversation = std::make_shared<Conversation>();
	if (!readConversation(record, address, UINT32_MAX, *conversation)) // the record knows the size
		return {};
	return conversation;
}
#endif

}
