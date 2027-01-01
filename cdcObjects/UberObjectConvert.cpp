#include <type_traits>
#include "UberObjectConvert.h"
#include "cdcResource/BlockCopy.h"

namespace cdc {
namespace {

using Prop = dtp::UberObjectProp;
using Block = SectionBlock;

class Converter {
	const SectionRecord& record;
	std::vector<std::shared_ptr<void>>& arrays;

	template<class T> T *allocate(uint32_t count) {
		std::shared_ptr<T> array(new T[count](), std::default_delete<T[]>());
		arrays.push_back(array);
		return array.get();
	}

	// An empty array stays different from a missing one, for example for queries. Its address may be
	// the end of the section.
	template<class T, class Convert>
	bool array(const Block& owner, uint32_t offset, uint32_t count, uint32_t stride, T *&out, Convert convert) {
		uintptr_t address;
		Block block;
		if (!owner.pointer(offset, address))
			return false;
		if (!address)
			return !count;
		const uint32_t alignment = stride < 4 ? 1 : 4;
		if (count && !block.find(record, address, count, stride, alignment))
			return false;
		T *elements = allocate<T>(count ? count : 1);
		for (uint32_t i = 0; i < count; i++)
			if (!block.find(record, address + i * stride, 1, stride, alignment) || !convert(block, elements[i]))
				return false;
		out = elements;
		return true;
	}

	template<class T> bool words(const Block& owner, uint32_t offset, uint32_t count, T *&out) {
		return array(owner, offset, count, sizeof(T), out, [](const Block& block, T& element) {
			copyWords(block, 0, sizeof(T), reinterpret_cast<char*>(&element));
			return true;
		});
	}

	bool query(const Block& block, Prop::Query& out) {
		COPY_WORDS(Prop::Query, dword0, numConditions, 0, 0x10);
		return !block.address(0x10) ? !block.slot(0x10) && !block.raw(0x10) :
			words(block, 0x10, out.numConditions, out.conditions);
	}

	bool queryAt(const Block& owner, uint32_t offset, Prop::Query *&out) {
		uintptr_t address;
		Block block;
		if (!owner.pointer(offset, address))
			return false;
		if (!address)
			return true;
		out = allocate<Prop::Query>(1);
		return block.find(record, address, 1, 0x14) && query(block, *out);
	}

	bool queries(const Block& owner, uint32_t offset, uint32_t count, Prop::Query **&out) {
		return array(owner, offset, count, 4, out, [&](const Block& block, Prop::Query *&q) { return queryAt(block, 0, q); });
	}

	bool transition(const Block& block, Prop::Transition& out) {
		COPY_WORDS(Prop::Transition, dword0, trigger, 0, 0x1C);
		if (out.trigger == 0x2E) {
			out.message = nullptr;
			if (!block.string(record, 0x1C, out.message))
				return false;
		} else if (out.trigger != 11)
			out.signal = block.word(0x1C);
		else if (out.query = nullptr; !queryAt(block, 0x1C, out.query))
			return false;
		COPY_WORDS(Prop::Transition, byte20, numFlagConditions, 0x20, 0x38);
		COPY_WORDS(Prop::Transition, flags, flags, 0x3C, 0x3D);
		return words(block, 0x38, out.numFlagConditions, out.flagConditions);
	}

	// Some steps point to their value. That has no place for a native pointer, so it holds the value
	void action(const Block& block, uint32_t at, Prop::Action& out) {
		Block value;
		if (out.kind == 9 && block.address(at + 4) && value.find(record, block.address(at + 4), 1, 4))
			out.args[0] = value.word(0);
	}

	template<class T> bool actions(const Block& owner, uint32_t offset, uint32_t count, T *&out) {
		return array(owner, offset, count, sizeof(T), out, [&](const Block& block, T& element) {
			copyWords(block, 0, sizeof(T), reinterpret_cast<char*>(&element));
			if constexpr (std::is_same_v<T, Prop::Action>)
				action(block, 0, element);
			else if constexpr (std::is_same_v<T, Prop::ConditionalAction>)
				action(block, offsetof(T, action), element.action);
			else if (element.kind == Prop::Command::RunAction)
				action(block, offsetof(T, action), element.action);
			return true;
		});
	}

	bool state(const Block& block, Prop::State& out, const Prop::SectionProp& section, uintptr_t transitions) {
		COPY_WORDS(Prop::State, gap0, numTransitions, 0, 0x10);
		out.numEnterActions = block.raw(0x14);
		out.numLeaveActions = block.raw(0x1C);
		out.numConditionalEnterActions = block.raw(0x24);
		out.numConditionalLeaveActions = block.raw(0x2C);
		return array(block, 0x10, out.numTransitions, 4, out.transitions, [&](const Block& entry, Prop::Transition *&t) {
				const uintptr_t offset = entry.address(0) - transitions;
				if (!entry.address(0) || offset % 0x40 || offset / 0x40 >= section.numTransitions)
					return false;
				t = &section.transitions[offset / 0x40];
				return true;
			}) &&
			actions(block, 0x18, out.numEnterActions, out.enterActions) &&
			actions(block, 0x20, out.numLeaveActions, out.leaveActions) &&
			actions(block, 0x28, out.numConditionalEnterActions, out.conditionalEnterActions) &&
			actions(block, 0x30, out.numConditionalLeaveActions, out.conditionalLeaveActions);
	}

	bool use(const Block& block, uint32_t at, Prop::Use& out) {
		static_assert(offsetof(Prop::Use, axis) == 0x1C);
		copyWords(block, at, at + 0x20, reinterpret_cast<char*>(&out));
		out.numPlayerActions = block.raw(at + 0x24);
		return array(block, at + 0x20, out.numPlayerActions, 1, out.playerActions,
			[](const Block& entry, uint8_t& id) { id = uint8_t(*entry.start); return true; });
	}

	bool screen(const Block& block, Prop::Screen& out) {
		COPY_WORDS(Prop::Screen, kind, index, 0, 8);
		return !block.address(8) ? !block.slot(8) && !block.raw(8) : words(block, 8, 1, out.description);
	}

	bool section(const Block& block, Prop::SectionProp& out) {
		COPY_WORDS(Prop::SectionProp, dword0, numStates, 0, 0x10);
		out.numTransitions = block.raw(0x14);
		COPY_WORDS(Prop::SectionProp, initialState, numFlags, 0x1C, 0x24);
		COPY_WORDS(Prop::SectionProp, modelIndex, pad29, 0x28, 0x48);
		out.numScreens = block.raw(0x4C);
		COPY_WORDS(Prop::SectionProp, pad50, pad50, 0x50, 0xB4);
		out.numMotions = block.raw(0xB4);
		COPY_WORDS(Prop::SectionProp, padBC, lookAtMarker, 0xBC, 0x120);
		COPY_WORDS(Prop::SectionProp, pad148, pad148, 0x148, 0x2F0);
		return use(block, 0x120, out.use) && array(block, 0x18, out.numTransitions, 0x40, out.transitions,
				[&](const Block& entry, Prop::Transition& t) { return transition(entry, t); }) &&
			array(block, 0x10, out.numStates, 0x34, out.states,
				[&](const Block& entry, Prop::State& s) { return state(entry, s, out, block.address(0x18)); }) &&
			array(block, 0x24, out.numFlags, 1, out.flags,
				[](const Block& entry, uint8_t& flag) { flag = uint8_t(*entry.start); return true; }) &&
			array(block, 0x48, out.numScreens, 0xC, out.screens,
				[&](const Block& entry, Prop::Screen& s) { return screen(entry, s); }) &&
			words(block, 0xB8, out.numMotions, out.motions);
	}

	bool handler(const Block& block, Prop::Handler& out) {
		COPY_WORDS(Prop::Handler, dword0, numCommands, 0, 8);
		out.numQueries = block.raw(0xC);
		return actions(block, 8, out.numCommands, out.commands) && queries(block, 0x10, out.numQueries, out.queries);
	}

	bool reaction(const Block& block, Prop::Reaction& out) {
		COPY_WORDS(Prop::Reaction, dword0, numQueries, 0, 8);
		COPY_WORDS(Prop::Reaction, section, objectId, 0xC, 0x24);
		return queries(block, 8, out.numQueries, out.queries);
	}

public:
	Converter(const SectionRecord& record, NativeUberObject& native) : record(record), arrays(native.arrays) {}

	bool object(const Block& block, Prop& out) {
		COPY_WORDS(Prop, version, numSections, 0, 0xC);
		out.numMessages = block.raw(0x10);
		out.numHandlers = block.raw(0x18);
		out.numReactions = block.raw(0x20);
		COPY_WORDS(Prop, dword28, numQueries, 0x28, 0x34);
		return array(block, 0xC, out.numSections, 0x2F0, out.sectionList,
				[&](const Block& entry, Prop::SectionProp& s) { return section(entry, s); }) &&
			words(block, 0x14, out.numMessages, out.messages) &&
			array(block, 0x1C, out.numHandlers, 0x14, out.handlers,
				[&](const Block& entry, Prop::Handler& h) { return handler(entry, h); }) &&
			array(block, 0x24, out.numReactions, 0x24, out.reactions,
				[&](const Block& entry, Prop::Reaction& r) { return reaction(entry, r); }) &&
			array(block, 0x34, out.numQueries, 0x14, out.queries,
				[&](const Block& entry, Prop::Query& q) { return query(entry, q); });
	}

	bool objectUse(const Block& block, Prop& out) {
		COPY_WORDS(Prop, pad38, pad38, 0x38, 0x84);
		return use(block, 0x84, out.use);
	}
};

}

bool convertUberObject(const SectionRecord& record, uintptr_t address, NativeUberObject& native) {
	Block block, whole, longer;
	Converter converter(record, native);
	return block.find(record, address, 1, 0x38) && converter.object(block, native.prop) &&
#ifdef ICARUS_NATIVE_RESOURCES // others have no place for it
		(!longer.find(record, address, 1, 0xC0) || (native.prop.flags = longer.raw(0xBC), true)) &&
#endif
		(!whole.find(record, address, 1, 0xAC) || converter.objectUse(whole, native.prop));
}

}
