#include <algorithm>
#include <cstring>
#include "UberObjectState.h"

using Prop = dtp::UberObjectProp;

namespace {

// How a transition starts. Others are listed in Fires.
enum TriggerKind : uint32_t {
	Time = 1, Always = 4, WhileQuery = 11, OnSignal = 15, OnLocalSignal = 18, OnMessage = 0x2E, OnUse = 0x13, ItemMissing = 0x1C, ItemPresent = 0x1D
};

enum ActionKind : uint32_t {
	RemoveThisSection = 5, SendEvent = 0xC, BroadcastSignal = 0x10, SetSectionFlag = 0x22,
	// of the DX3 object
	BreakSections = 0x2C, ActOutput = 0x37, CheckItem = 0x38, SetInvulnerable = 0x4B
};

constexpr uint8_t maxDepth = 10;
constexpr uint8_t maxTransitionDepth = 100; // retail has no limit. The rest follows in the next frame.

uint32_t bitOf(uint32_t bit) { return 1u << (bit & 31); }

}

UberObjectState::UberObjectState(const Prop& prop, UberObjectHost& host) :
	prop(prop), host(host), sections(prop.numSections)
{
	health = prop.GetBreaking().health;
	for (uint32_t s = 0; s < prop.numSections; s++) {
		auto& info = prop.sectionList[s];
		sections[s].health = info.health;
		for (uint32_t i = 0; i < info.numFlags; i++)
			if (info.flags[i])
				sections[s].flags |= bitOf(i);
	}
}

bool UberObjectState::Holds(const Prop::Query *query) const { // 0x4EFED0
	if (!query)
		return false;
	if (!query->conditions)
		return true;
	bool result = query->op == Prop::Query::All;
	for (uint32_t i = 0; i < query->numConditions; i++) {
		auto& c = query->conditions[i];
		const Section *section = HasSection(c.section) ? &sections[c.section] : nullptr;
		bool holds = c.section >= 0 && c.section < int32_t(sections.size());
		switch (c.kind) {
		case Prop::Condition::State:
			if (c.sub == 0)
				holds = section && section->state >= 0 && section->state == c.value;
			else if (c.sub == 1)
				holds = section && !(section->state >= 0 && section->state == c.value);
			break;
		case Prop::Condition::SectionMissing:
			holds = !section;
			break;
		case Prop::Condition::Flag:
			if (c.value == 0 || c.value == 1)
				holds = section && bool(section->flags & bitOf(c.sub)) == (c.value == 0);
			break;
		default:
			holds = result;
		}
		if (query->op == Prop::Query::All)
			result = result && holds;
		else if (query->op == Prop::Query::Any)
			result = result || holds;
	}
	return query->invert ? !result : result;
}

bool UberObjectState::Test(uint32_t query) const {
	return query < prop.numQueries && Holds(&prop.queries[query]);
}

bool UberObjectState::FlagsMatch(uint32_t s, const Prop::Transition& t) const {
	for (uint32_t i = 0; i < t.numFlagConditions; i++)
		if (bool(sections[s].flags & bitOf(t.flagConditions[i].bit)) != bool(t.flagConditions[i].wanted))
			return false;
	return true;
}

bool UberObjectState::FlagsAllow(uint32_t s, const Prop::Transition& t) {
	return FlagsMatch(s, t) && (!(t.flags & Prop::Transition::Chance) || host.RandomPercent() < t.chance);
}

// Whether the transition starts by itself
bool UberObjectState::Fires(uint32_t s, const Prop::Transition& t) {
	switch (t.trigger) {
	case Time:
		return sections[s].time >= t.seconds - 0.001f;
	case Always:
		return true;
	case WhileQuery:
		return Holds(t.query);
	case ItemMissing:
	case ItemPresent:
		// Nothing was checked yet in most cases, which counts as missing
		if (!sections[s].itemKnown) {
			host.Report(UberObjectHost::Missing::Trigger, t.trigger);
			return false;
		}
		return t.trigger == ItemMissing;
	case 2: // game mode
	case 13: case 14: // fell over, stands again
	case 0x1B: case 0x21: case 0x22: case 0x26: case 0x34: // player and AI
		host.Report(UberObjectHost::Missing::Trigger, t.trigger);
		return false;
	default: // only signals and commands start them
		return false;
	}
}

void UberObjectState::Process(float seconds) { // 0x4F3510
	// The leaves of a door end their animations together. If the script of the door reacts to the first
	// one by closing it, the others must not miss that, see Trigger. How retail avoids this is unknown.
	for (auto& section : sections) {
		section.due = false;
		if (section.present && section.transition >= 0) {
			section.animation -= seconds;
			section.due = section.animation <= 0.f;
		}
	}
	for (uint32_t s = 0; s < sections.size(); s++) {
		auto& section = sections[s];
		if (!section.present)
			continue;
		if (section.removal >= 0.f && (section.removal -= seconds) <= 0.f) {
			Prop::Action remove {};
			remove.kind = RemoveThisSection;
			Act(s, remove);
			continue;
		}
		if (!section.started)
			Start(s);
		if (section.transition >= 0) {
			if (section.due)
				EndTransition(s);
		} else {
			CheckTransitions(s);
			section.time += seconds;
		}
	}
}

void UberObjectState::EndTransition(uint32_t s) {
	auto& section = sections[s];
	section.due = false;
	EnterState(s, prop.sectionList[s].transitions[section.transition].target);
}

void UberObjectState::Start(uint32_t s) {
	if (!sections[s].started) {
		sections[s].started = true;
		EnterState(s, prop.sectionList[s].initialState);
	}
}

void UberObjectState::EnterState(uint32_t s, int32_t state) {
	auto& section = sections[s];
	auto& info = prop.sectionList[s];
	if (section.broken)
		return;
	if (!section.ready) {
		section.queuedState = state;
		section.queuedTransition = -1;
		return;
	}
	// Some shipped transitions have the target -1. They never end.
	if (state != section.state && state >= 0 && uint32_t(state) < info.numStates &&
		++section.depth < (section.transition >= 0 ? maxTransitionDepth : maxDepth))
	{
		section.ready = false;
		LeaveState(s);
		if (section.transition >= 0) {
			React(Prop::Reaction::TransitionFinished, s, section.transition, section.user);
			section.transition = -1;
		}
		section.state = state;
		auto& entered = info.states[state];
		Act(s, entered.enterActions, entered.numEnterActions, entered.conditionalEnterActions, entered.numConditionalEnterActions);
		section.time = 0.f;
		React(Prop::Reaction::Entered, s, state, section.user);
		section.ready = true;
		if (section.transition < 0 && section.depth < maxDepth)
			CheckTransitions(s);
		ProcessQueue(s);
	}
	section.depth = 0;
}

void UberObjectState::LeaveState(uint32_t s) {
	auto& section = sections[s];
	if (section.state >= 0) {
		auto& left = StateOf(s);
		Act(s, left.leaveActions, left.numLeaveActions, left.conditionalLeaveActions, left.numConditionalLeaveActions);
		React(Prop::Reaction::Left, s, section.state, section.user);
	}
	section.state = -1;
}

void UberObjectState::StartTransition(uint32_t s, int32_t transition) {
	auto& section = sections[s];
	for (;;) {
		if (!section.ready) {
			section.queuedTransition = transition;
			section.queuedState = -1;
			return;
		}
		auto& t = prop.sectionList[s].transitions[transition];
		section.ready = false;
		LeaveState(s);
		section.transition = transition;
		section.animation = 0.f;
		section.due = false;
		if ((t.flags & Prop::Transition::Animate) && t.animation != 0xFFFF) {
			host.PlayAnimation(s, t.animation);
			section.played = t.animation;
			if (t.flags & Prop::Transition::WaitForAnimation)
				section.animation = host.AnimationLength(s, t.animation);
		}
		React(Prop::Reaction::TransitionStarted, s, transition, section.user);
		section.ready = true;
		if (section.transition == transition && section.animation <= 0.f)
			EnterState(s, t.target);
		section.ready = true;
		if (section.queuedState >= 0) {
			ProcessQueue(s);
			return;
		}
		if (section.queuedTransition < 0)
			return;
		transition = section.queuedTransition;
		section.queuedTransition = -1;
	}
}

void UberObjectState::ProcessQueue(uint32_t s) { // 0x4EF230
	auto& section = sections[s];
	if (section.queuedState >= 0) {
		const int32_t state = section.queuedState;
		section.queuedState = section.queuedTransition = -1;
		EnterState(s, state);
	} else if (section.queuedTransition >= 0) {
		const int32_t transition = section.queuedTransition;
		section.queuedTransition = -1;
		StartTransition(s, transition);
	}
}

void UberObjectState::CheckTransitions(uint32_t s) { // 0x4F3340
	if (sections[s].state < 0)
		return;
	auto& state = StateOf(s);
	for (uint32_t i = 0; i < state.numTransitions; i++) {
		auto& t = *state.transitions[i];
		if (Fires(s, t) && FlagsAllow(s, t))
			return StartTransition(s, int32_t(&t - prop.sectionList[s].transitions));
	}
}

// Starts the first transition that waits for this. 0x4F3400, 0x4F3C60 and 0x4F3CD0
void UberObjectState::Trigger(uint32_t s, uint32_t trigger, const uint32_t *signal) {
	auto& section = sections[s];
	if (section.transition >= 0 && section.due && section.ready)
		EndTransition(s);
	if (section.transition >= 0 || !section.started || section.state < 0)
		return;
	auto& state = StateOf(s);
	for (uint32_t i = 0; i < state.numTransitions; i++) {
		auto& t = *state.transitions[i];
		if (t.trigger == trigger && (!signal || t.signal == *signal) && FlagsAllow(s, t))
			return StartTransition(s, int32_t(&t - prop.sectionList[s].transitions));
	}
}

const Prop::Use *UberObjectState::GetUse(uint32_t s) const { // 0x706AA0
	if (!HasSection(int32_t(s)))
		return nullptr;
	auto& own = prop.sectionList[s].use;
	auto& use = own.kind ? own : prop.use;
	return use.kind == Prop::Use::UberObject ? &use : nullptr;
}

int32_t UberObjectState::FindUse(uint32_t s) const { // 0x7095A0
	if (!HasSection(int32_t(s)) || sections[s].transition >= 0 || sections[s].state < 0)
		return -1;
	auto& state = StateOf(s);
	for (uint32_t i = 0; i < state.numTransitions; i++) {
		auto& t = *state.transitions[i];
		if (t.trigger == OnUse && FlagsMatch(s, t))
			return int32_t(&t - prop.sectionList[s].transitions);
	}
	return -1;
}

void UberObjectState::Use(uint32_t s, int32_t transition, uint32_t user) { // 0x708450
	if (transition < 0 || FindUse(s) != transition)
		return; // something changed
	sections[s].user = user;
	StartTransition(s, transition);
}

void UberObjectState::Message(const char *name) { // 0x704D00
	for (uint32_t s = 0; s < sections.size(); s++) {
		auto& section = sections[s];
		if (!section.present || section.transition >= 0 || !section.started || section.state < 0)
			continue;
		auto& state = StateOf(s);
		for (uint32_t i = 0; i < state.numTransitions; i++) {
			auto& t = *state.transitions[i];
			if (t.trigger == OnMessage && t.message && !std::strcmp(t.message, name) && FlagsAllow(s, t)) {
				StartTransition(s, int32_t(&t - prop.sectionList[s].transitions));
				break;
			}
		}
	}
}

void UberObjectState::Signal(uint32_t signal) {
	for (uint32_t s = 0; s < sections.size(); s++)
		if (sections[s].present)
			Trigger(s, OnSignal, &signal);
}

void UberObjectState::SendTrigger(uint32_t s, uint32_t trigger) {
	if (HasSection(int32_t(s)))
		Trigger(s, trigger, nullptr);
}

void UberObjectState::SetFlag(uint32_t s, uint32_t bit, bool value) { // 0x4F0C60
	if (value)
		sections[s].flags |= bitOf(bit);
	else
		sections[s].flags &= ~bitOf(bit);
	React(Prop::Reaction::FlagSet, -1, s, sections[s].user, bit, value);
}

void UberObjectState::Event(uint32_t index) { // 0x4F0090
	if (index >= prop.numHandlers)
		return;
	auto& handler = prop.handlers[index];
	for (uint32_t i = 0; i < handler.numQueries; i++)
		if (handler.queries[i] && !Holds(handler.queries[i]))
			return;
	for (uint32_t i = 0; i < handler.numCommands; i++)
		if (HasSection(handler.commands[i].section))
			Command(handler.commands[i]);
}

void UberObjectState::SendStartEvents(const uint32_t *events, uint32_t count) { // 0x4F25E9
	if (sentStartEvents)
		return;
	sentStartEvents = true;
	for (uint32_t i = 0; i < count; i++)
		Event(events[i]);
}

void UberObjectState::Command(const Prop::Command& command) {
	const uint32_t s = command.section;
	Start(s);
	switch (command.kind) {
	case Prop::Command::EnterState:
		return EnterState(s, int32_t(command.arg));
	case Prop::Command::StartTransition:
		if (sections[s].state >= 0 && command.arg < prop.sectionList[s].numTransitions) {
			auto *t = &prop.sectionList[s].transitions[command.arg];
			auto& state = StateOf(s);
			for (uint32_t i = 0; i < state.numTransitions; i++)
				if (state.transitions[i] == t)
					return StartTransition(s, int32_t(command.arg));
		}
		return;
	case Prop::Command::Signal:
		return Trigger(s, OnSignal, &command.arg);
	case Prop::Command::LocalSignal:
		return Trigger(s, OnLocalSignal, &command.arg);
	case Prop::Command::SetFlag:
		return SetFlag(s, command.arg, command.value != 0);
	case Prop::Command::RunAction:
		return Act(s, command.action);
	case Prop::Command::Output:
		return host.SendOutput(command.arg);
	case Prop::Command::Trigger:
		return Trigger(s, command.arg, nullptr);
	default:
		host.Report(UberObjectHost::Missing::Command, command.kind);
	}
}

void UberObjectState::Act(uint32_t s, const Prop::Action& action) {
	switch (action.kind) {
	case SendEvent:
		return Event(action.args[0]);
	case BroadcastSignal:
		return host.Broadcast(action.args[0]);
	case SetSectionFlag:
		if (HasSection(int32_t(action.args[0])))
			SetFlag(action.args[0], action.args[1], uint8_t(action.args[2]) != 0);
		return;
	case ActOutput:
		return host.SendOutput(action.args[0]);
	case BreakSections:
		return Break(StageOf(action));
	case SetInvulnerable:
		isInvulnerable = uint8_t(action.args[0]) != 0;
		return;
	case CheckItem: // whether the player has it
		sections[s].itemKnown = false;
		break;
	case RemoveThisSection:
		RemoveSection(s);
		break;
	}
	if (!host.Act(s, action))
		host.Report(UberObjectHost::Missing::Action, action.kind);
}

void UberObjectState::Act(uint32_t s, const Prop::Action *actions, uint32_t count,
	const Prop::ConditionalAction *conditional, uint32_t numConditional) // 0x4F1C00
{
	auto& section = sections[s];
	const int32_t state = section.state;
	for (uint32_t i = 0; i < count && section.state == state; i++)
		Act(s, actions[i]);
	for (uint32_t i = 0; i < numConditional && section.state == state; i++)
		if (uint8_t(bool(section.flags & bitOf(conditional[i].bit))) == conditional[i].wanted)
			Act(s, conditional[i].action);
}

void UberObjectState::React(uint32_t kind, int32_t section, int32_t subject, uint32_t user, uint32_t bit, bool value) {
	if (!prop.numReactions || !host.HasScript())
		return;
	for (uint32_t i = 0; i < prop.numReactions; i++) {
		auto& r = prop.reactions[i];
		if (r.kind != kind || r.subject != subject)
			continue;
		if (kind == Prop::Reaction::FlagSet ? r.bit != bit || r.value != uint8_t(value) : r.section != section)
			continue;
		if (r.once && (reacted & bitOf(i)))
			continue;
		bool wanted = true;
		for (uint32_t q = 0; q < r.numQueries && wanted; q++)
			wanted = !r.queries[q] || Holds(r.queries[q]);
		if (!wanted)
			continue;
		host.React(i, r.objectId, user);
		if (r.once)
			reacted |= bitOf(i);
	}
}

// Steps point to a stage of the object. Converted ones have its number instead, see UberObjectConvert.cpp
const Prop::BreakStage *UberObjectState::StageOf(const Prop::Action& action) const {
#ifdef ICARUS_NATIVE_RESOURCES
	const auto& all = prop.GetBreaking();
	return action.args[0] && action.args[0] <= all.numStages ? &all.stages[action.args[0] - 1] : nullptr;
#else
	return reinterpret_cast<const Prop::BreakStage*>(uintptr_t(action.args[0]));
#endif
}

bool UberObjectState::CanBeHurt() const {
	return !isInvulnerable && ((prop.GetBreaking().flags & 1) ||
		std::any_of(prop.sectionList, prop.sectionList + prop.numSections, [](auto& section) { return section.healthFlags & 1; }));
}

bool UberObjectState::Fits(const Prop::BreakStage& stage, const Damage& damage, float before, float now, uint32_t hiddenGroups) {
	using Stage = Prop::BreakStage;
	const bool passes = stage.limit >= now && stage.limit < before;
	switch (stage.kind) {
	case Stage::HealthBelow:
		if (!passes)
			return false;
		break;
	case Stage::DamageAbove:
		if (!(damage.amount >= stage.limit))
			return false;
		break;
	case Stage::DamageType:
		if (damage.type != stage.type)
			return false;
		break;
	case Stage::HealthBelowByType:
		if (!passes || (damage.type == stage.damageType) == bool(stage.isOtherType))
			return false;
		break;
	default:
		return false;
	}
	if (stage.needsPart && damage.type != 4 && damage.type != 0xA && damage.type != 0xE &&
		std::none_of(stage.parts, stage.parts + stage.numParts, [&](uint8_t part) { return damage.parts & bitOf(part); }))
		return false;
	return !stage.needsGroup || !stage.numGroups ||
		std::any_of(stage.groups, stage.groups + stage.numGroups, [&](uint8_t group) { return !(hiddenGroups & bitOf(group - 1u)); });
}

void UberObjectState::Hurt(uint32_t s, const Damage& damage) {
	enum : uint32_t { OnlySection = 0xC, HurtByPlayer = 0x32, HurtByOther = 0x33 };
	if (!HasSection(int32_t(s)) || host.IsProtected())
		return;
	const auto& whole = prop.GetBreaking();
	if (damage.type != OnlySection && (whole.flags & 1) && !isInvulnerable && health > 0.f) { // 0x70D660
		const float before = health;
		switch (damage.type) {
		case 7: case 0x10: case 0x11: case 0x17: case 0x19: // but stages can still ask for these types
			break;
		default:
			health = std::max(health - damage.amount, 0.f);
		}
		for (uint32_t i = 0; i < sections.size(); i++)
			SendTrigger(i, damage.byPlayer ? HurtByPlayer : HurtByOther);
		for (uint32_t i = 0; i < whole.numStages && damage.amount > 0.f; i++)
			if (Fits(whole.stages[i], damage, before, health, 0))
				Break(&whole.stages[i]);
	}
	auto& section = sections[s];
	auto& info = prop.sectionList[s];
	if (!section.present || !(info.healthFlags & 1) || isInvulnerable || !(section.health > 0.f))
		return;
	const float before = section.health;
	section.health = std::max(before - damage.amount, 0.f);
	if (!(damage.amount > 0.f) || section.broken)
		return;
	const float now = section.health;
	for (uint32_t i = 0; i < info.numBreakStages; i++)
		if (info.breakStages[i] && Fits(*info.breakStages[i], damage, before, now, host.HiddenGroups(s)))
			Break(s, *info.breakStages[i]);
}

void UberObjectState::Break(const Prop::BreakStage *stage) {
	for (uint32_t s = 0; stage && s < sections.size(); s++) {
		auto& info = prop.sectionList[s];
		if (sections[s].present && !sections[s].broken &&
			std::find(info.breakStages, info.breakStages + info.numBreakStages, stage) != info.breakStages + info.numBreakStages)
			Break(s, *stage);
	}
}

void UberObjectState::Break(uint32_t s, const Prop::BreakStage& stage) { // 0x70BBB0
	const uint32_t number = uint32_t(&stage - prop.GetBreaking().stages);
	const bool isFirst = std::find(ranStages.begin(), ranStages.end(), number) == ranStages.end();
	if (isFirst)
		ranStages.push_back(number);
	auto& section = sections[s];
	// Retail forgets the state after the effects. They cannot give it another one here, which would be lost
	if (!stage.keeps) {
		section.broken = true;
		section.state = section.transition = section.queuedState = section.queuedTransition = -1;
		section.due = false;
	}
	for (uint32_t i = 0; i < stage.numEffects; i++) {
		auto& effect = stage.effects[i];
		if (std::all_of(effect.queries, effect.queries + effect.numQueries, [&](auto *query) { return !query || Holds(query); }))
			Run(s, effect, isFirst);
	}
}

void UberObjectState::Run(uint32_t s, const Prop::BreakEffect& effect, bool isFirst) {
	using Effect = Prop::BreakEffect;
	const auto real = [&](uint32_t i) { float value; std::memcpy(&value, &effect.args[i], 4); return value; };
	auto& section = sections[s];
	switch (effect.kind) {
	case Effect::FadeOut: // TODO: it goes at once at the end, retail makes it transparent
		if (const float after = std::max(real(0) + real(1), 0.f); uint8_t(effect.args[2]))
			section.removal = section.removal >= 0.f ? std::min(section.removal, after) : after;
		return;
	case Effect::RemoveAfter:
		section.removal = std::max(real(0), 0.f);
		return;
	case Effect::StartEffect:
		return host.Report(UberObjectHost::Missing::BreakEffect, effect.kind);
	}
	if (!isFirst)
		return;
	const uint32_t other = effect.args[0];
	const auto act = [&](uint32_t kind) {
		if (!HasSection(int32_t(other)) || uint8_t(effect.args[1]) == 0xFF)
			return;
		Prop::Action action {};
		action.kind = kind;
		action.args[0] = uint8_t(effect.args[1]);
		Act(other, action);
	};
	switch (effect.kind) {
	case Effect::PlayAnimation:
		if (HasSection(int32_t(other)))
			host.PlayAnimation(other, effect.args[1] >> 16);
		return;
	case Effect::EnterState:
		if (HasSection(int32_t(other))) {
			Start(other);
			EnterState(other, int32_t(effect.args[1]));
		}
		return;
	case Effect::SendEvent:
		return Event(effect.args[0]);
	case Effect::SetModel:
		return act(1);
	case Effect::SetPassable:
		return act(0x52);
	case Effect::ShowGroup:
		return host.SetHiddenGroups(s, host.HiddenGroups(s) & ~bitOf(effect.args[0] - 1));
	case Effect::HideGroup:
		return host.SetHiddenGroups(s, host.HiddenGroups(s) | bitOf(effect.args[0] - 1));
	default: // also pieces, which need physics
		host.Report(UberObjectHost::Missing::BreakEffect, effect.kind);
	}
}

UberObjectState::Saved UberObjectState::Save() const {
	Saved to {sections, reacted, sentStartEvents, health, isInvulnerable, ranStages};
	for (uint32_t s = 0; s < sections.size(); s++)
		to.sections[s].hiddenGroups = sections[s].present ? host.HiddenGroups(s) : 0;
	return to;
}

void UberObjectState::Restore(const Saved& saved) {
	if (saved.sections.size() != sections.size())
		return;
	const auto shows = [](const Prop::Action& action) { return (action.kind >= 1 && action.kind <= 3) || action.kind == 0x21 || action.kind == 0x3D; };
	reacted = saved.reacted;
	sentStartEvents = saved.sentStartEvents;
	health = saved.health;
	isInvulnerable = saved.isInvulnerable;
	ranStages = saved.ranStages;
	for (uint32_t s = 0; s < sections.size(); s++) {
		auto& section = sections[s];
		auto& from = saved.sections[s];
		if (section.present && !from.present) {
			Prop::Action remove {};
			remove.kind = RemoveThisSection;
			host.Act(s, remove);
		}
		const bool present = section.present && from.present;
		section = from;
		section.present = present;
		if (present)
			host.SetHiddenGroups(s, section.hiddenGroups);
		if (!present || !section.started)
			continue;
		if (section.played != 0xFFFF)
			host.PlayAnimation(s, section.played); // from its beginning
		if (section.state < 0)
			continue;
		auto& state = StateOf(s);
		for (uint32_t i = 0; i < state.numEnterActions; i++)
			if (shows(state.enterActions[i]))
				host.Act(s, state.enterActions[i]);
		for (uint32_t i = 0; i < state.numConditionalEnterActions; i++)
			if (auto& c = state.conditionalEnterActions[i]; shows(c.action) && uint8_t(bool(section.flags & bitOf(c.bit))) == c.wanted)
				host.Act(s, c.action);
	}
}

void UberObjectState::RemoveSection(uint32_t section) {
	if (section < sections.size())
		sections[section].present = false;
}
