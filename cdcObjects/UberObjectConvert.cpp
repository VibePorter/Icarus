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
	uintptr_t stagesAt = 0; // the break stages of the object, others point into them
	const Prop::Breaking *breaking = nullptr;

	static constexpr uint32_t stageBytes = 0x34;

	// The number of a stage of the object, or none
	bool stageIndex(uintptr_t address, uint32_t& index) const {
		const uintptr_t offset = address - stagesAt;
		if (!breaking || !address || address < stagesAt || offset % stageBytes || offset / stageBytes >= breaking->numStages)
			return false;
		index = uint32_t(offset / stageBytes);
		return true;
	}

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
		if (uint32_t stage; out.kind == 0x2C && stageIndex(block.address(at + 4), stage))
			out.args[0] = stage + 1; // see UberObjectState::StageOf
		if (out.kind == 0x36 && block.address(at + 8) && value.find(record, block.address(at + 8), 1, 4))
			out.args[1] = value.word(0);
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

	bool bytes(const Block& block, uint32_t offset, uint32_t count, uint8_t *&out) {
		return array(block, offset, count, 1, out, [](const Block& entry, uint8_t& value) { value = uint8_t(*entry.start); return true; });
	}

	bool breakStage(const Block& block, Prop::BreakStage& out) {
		COPY_WORDS(Prop::BreakStage, kind, numEffects, 0, 0x14);
		COPY_WORDS(Prop::BreakStage, keeps, numParts, 0x18, 0x20);
		COPY_WORDS(Prop::BreakStage, needsGroup, numGroups, 0x24, 0x2C);
		out.dword30 = block.word(0x30);
		return bytes(block, 0x20, out.numParts, out.parts) && bytes(block, 0x2C, out.numGroups, out.groups) &&
			array(block, 0x14, out.numEffects, 0x18, out.effects, [&](const Block& entry, Prop::BreakEffect& effect) {
				copyWords(entry, 0, 0x14, reinterpret_cast<char*>(&effect));
				return queries(entry, 0x14, effect.numQueries, effect.queries);
			});
	}

	bool section(const Block& block, Prop::SectionProp& out) {
		COPY_WORDS(Prop::SectionProp, dword0, numStates, 0, 0x10);
		out.numTransitions = block.raw(0x14);
		COPY_WORDS(Prop::SectionProp, initialState, numFlags, 0x1C, 0x24);
		COPY_WORDS(Prop::SectionProp, modelIndex, pad3C, 0x28, 0x48);
		out.numScreens = block.raw(0x4C);
		out.numBreakStages = block.raw(0x50);
		COPY_WORDS(Prop::SectionProp, healthFlags, pad60, 0x58, 0xB4);
		out.numMotions = block.raw(0xB4);
		COPY_WORDS(Prop::SectionProp, padBC, lookAtMarker, 0xBC, 0x120);
		COPY_WORDS(Prop::SectionProp, pad148, pad148, 0x148, 0x164);
		out.numLooks = block.raw(0x168);
		COPY_WORDS(Prop::SectionProp, pad16C, word2EE, 0x16C, 0x2F0);
		return use(block, 0x120, out.use) && array(block, 0x18, out.numTransitions, 0x40, out.transitions,
				[&](const Block& entry, Prop::Transition& t) { return transition(entry, t); }) &&
			array(block, 0x10, out.numStates, 0x34, out.states,
				[&](const Block& entry, Prop::State& s) { return state(entry, s, out, block.address(0x18)); }) &&
			array(block, 0x24, out.numFlags, 1, out.flags,
				[](const Block& entry, uint8_t& flag) { flag = uint8_t(*entry.start); return true; }) &&
			array(block, 0x48, out.numScreens, 0xC, out.screens,
				[&](const Block& entry, Prop::Screen& s) { return screen(entry, s); }) &&
			array(block, 0x54, out.numBreakStages, 4, out.breakStages, [&](const Block& entry, Prop::BreakStage *&stage) {
				uint32_t index = 0;
				const bool found = stageIndex(entry.address(0), index);
				stage = found ? &breaking->stages[index] : nullptr;
				return found || (!entry.slot(0) && !entry.raw(0));
			}) &&
			words(block, 0xB8, out.numMotions, out.motions) &&
			array(block, 0x164, out.numLooks, 8, out.looks, [&](const Block& entry, Prop::Look& look) {
				look.numChanges = entry.raw(4);
				return words(entry, 0, look.numChanges, look.changes);
			});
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

	// Before the rest, which refers to it
	bool objectBreaking(const Block& block, Prop::Breaking& out) {
		out.numStages = block.raw(0xB4);
		out.flags = block.raw(0xBC);
		const uint32_t health = block.raw(0xC0);
		std::memcpy(&out.health, &health, 4);
		if (!array(block, 0xB8, out.numStages, stageBytes, out.stages, [&](const Block& entry, Prop::BreakStage& stage) { return breakStage(entry, stage); }))
			return false;
		stagesAt = block.address(0xB8);
		breaking = &out;
		return true;
	}

	bool objectUse(const Block& block, Prop& out) {
		COPY_WORDS(Prop, pad38, pad38, 0x38, 0x74);
		COPY_WORDS(Prop, pad7C, pad7C, 0x7C, 0x84);
		out.numSettings = block.raw(0x74);
		return use(block, 0x84, out.use) && array(block, 0x78, out.numSettings, 8, out.settings, [&](const Block& entry, dtp::UberObjectSetting& setting) {
			setting.id = entry.word(0);
			return entry.wordAt(record, 4, setting.value);
		});
	}
};

}

bool convertUberObject(const SectionRecord& record, uintptr_t address, NativeUberObject& native) {
	Block block, whole, longer;
	Converter converter(record, native);
	return block.find(record, address, 1, 0x38) &&
#ifdef ICARUS_NATIVE_RESOURCES // others have no place for it
		(!longer.find(record, address, 1, 0xC4) || converter.objectBreaking(longer, native.prop.breaking)) &&
#endif
		converter.object(block, native.prop) &&
		(!whole.find(record, address, 1, 0xAC) || converter.objectUse(whole, native.prop));
}

}
