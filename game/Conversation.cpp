#include "Conversation.h"
#include <algorithm>

using cdc::Conversation;
using Node = Conversation::Node;

ConversationRunner::ConversationRunner(ConversationHost& host, std::shared_ptr<const Conversation> graph) :
	host(host), conversation(std::move(graph)), current(conversation->first)
{
	if (conversation->script)
		script = host.CreateScript(conversation->script);
}

void ConversationRunner::End() {
	if (said)
		host.StopSpeaking();
	said = false;
	ended = true;
}

void ConversationRunner::Activate(uint32_t place) {
	if (const Node *node = Options())
		for (auto& exit : node->exits)
			if (exit.option.place == place)
				active = place;
}

template<class Match> bool ConversationRunner::Choose(const Node& node, Match match) {
	for (auto& exit : node.exits)
		if (match(exit)) {
			chosen = exit.target;
			return true;
		}
	return false;
}

bool ConversationRunner::Fits(const Node& node, bool& known) { // 0x6C3FD0
	bool result = true;
	uint32_t how = 0;
	for (auto& query : node.queries) {
		if (query.kind != Conversation::Query::Objective) {
			host.Missing("a question about people or items");
			known = false;
			return false;
		}
		const bool same = uint32_t(host.ObjectiveState(query.args[0])) == query.args[2]; // 0x6C3D20
		const bool fits = query.args[1] == 0 ? same : query.args[1] == 1 && !same;
		result = how == 1 ? result && fits : how == 2 ? result || fits : fits;
		if ((how == 1 && !result) || (how == 2 && result))
			break;
		how = query.then;
	}
	return result;
}

template<class T> static bool compare(uint32_t how, T a, T b) { // 0x6CB460, 0x6CB520
	using Test = Conversation::Test;
	switch (how) {
	case Test::Less: return a < b;
	case Test::LessOrEqual: return a <= b;
	case Test::Equal: return a == b;
	case Test::NotEqual: return a != b;
	case Test::Greater: return a > b;
	case Test::GreaterOrEqual: return a >= b;
	}
	return false;
}

template<class T> static bool passes(const std::vector<Conversation::Test>& tests, T value) {
	bool result = false;
	uint32_t how = 0;
	for (auto& test : tests) { // from left to right
		const bool fits = compare(test.compare, value, T(test.value));
		result = how == 1 ? result && fits : how == 2 ? result || fits : fits;
		how = test.then;
	}
	return result;
}

ConversationRunner::Result ConversationRunner::Step(const Node& node, float seconds) {
	const bool first = !entered;
	entered = true;
	switch (node.type) {
	case Node::Line: // 0x6C7B30
		if (first) {
			commentary = host.IsDeveloper(node.line.speaker);
			if (commentary && !host.UsesCommentary())
				return Done;
			left = node.line.delay;
		} else {
			left -= seconds;
		}
		if (!said) {
			if (left > 0.f)
				return Running;
			said = true;
			left = node.line.sound ? node.line.delay : 0.f; // it lasts as long at least, 0x6C7992
			host.Say(node.line);
			return Running;
		}
		if (left > 0.f || host.IsSpeaking())
			return Running;
		said = false;
		return Done;
	case Node::Delay: // 0x6C9950
		left = first ? node.delay : left - seconds;
		return left > 0.f ? Running : DoneAtOnce;
	case Node::Random:
		return DoneAtOnce;
	case Node::Query: {
		bool known = true;
		const uint32_t result = Fits(node, known);
		return known && Choose(node, [&](auto& exit) { return uint8_t(exit.second) == result; }) ? DoneAtOnce : Ended;
	}
	case Node::Actions:
		for (auto& action : node.actions)
			if (action.kind != Conversation::Action::Comment)
				host.Act(action);
		Choose(node, [](auto& exit) { return exit.value == 0; }); // 1 if units could not be loaded
		return DoneAtOnce;
	case Node::Call: { // 0x6CACE0
		using Function = Conversation::Function;
		if (!script || node.function == Conversation::none) // retail reads before the first function
			return Ended;
		auto& function = conversation->functions[node.function];
		if (node.numArguments) {
			host.Missing("a function with arguments");
			return Ended;
		}
		const uint32_t result = host.Call(*script, function.name);
		if (function.returns == Function::Void)
			return node.exits.size() == 1 ? DoneAtOnce : Ended;
		if (function.returns != Function::Bool && function.returns != Function::Int) {
			host.Missing("a function that returns neither a bool nor an int");
			return Ended;
		}
		const uint32_t mask = function.returns == Function::Bool ? 0xFF : ~0u;
		return Choose(node, [&](auto& exit) { return (exit.value & mask) == (result & mask); }) ? DoneAtOnce : Ended;
	}
	case Node::SmartScript: // 0x6CB5D0. If no exit fits, any of them is taken
		if (!node.variable || (node.variableType != Node::Bool && node.variableType != Node::Int)) {
			host.Missing("a SmartScript that is not a bool or int variable");
			return Ended;
		}
		if (node.variableType == Node::Bool) {
			const uint32_t value = host.GetBool(node.variable);
			Choose(node, [&](auto& exit) { return passes(exit.tests, value); });
		} else {
			const int32_t value = host.GetInt(node.variable);
			Choose(node, [&](auto& exit) { return passes(exit.tests, value); });
		}
		return DoneAtOnce;
	case Node::Choice: // 0x6C9390, without a time limit
		if (first) {
			active = Conversation::none;
			accepted = false;
			for (auto& exit : node.exits)
				if (exit.option.condition || exit.option.place >= Conversation::Option::numPlaces) {
					host.Missing("a choice whose options have conditions");
					return Ended;
				}
			if (node.exits.empty()) // retail would wait for ever
				return Ended;
			choosing = true;
			return Running;
		}
		if (!accepted)
			return Running;
		choosing = false;
		Choose(node, [&](auto& exit) { return exit.option.place == active; });
		return Done;
	default:
		host.Missing(node.name.c_str());
		return Ended;
	}
}

bool ConversationRunner::Update(float seconds) {
	// Steps that take no time can lead to each other for ever, so the rest waits for the next frame
	for (size_t steps = 0; steps <= conversation->nodes.size(); steps++) {
		if (ended || current >= conversation->nodes.size())
			return false;
		auto& node = conversation->nodes[current];
		const Result result = Step(node, seconds);
		if (ended || result == Ended)
			return false;
		if (result == Running)
			return true;
		if (chosen == Conversation::none && !node.exits.empty()) // 0x6C3850
			chosen = node.exits[node.exits.size() > 1 ? host.Random(uint32_t(node.exits.size())) : 0].target;
		current = chosen;
		chosen = Conversation::none;
		entered = false;
		if (result == Done)
			break;
	}
	return current < conversation->nodes.size();
}

void Briefings::Play(uint32_t id) {
	if (runner && current == id)
		return;
	const bool commentary = host.UsesCommentary();
	if (!commentary) { // these two are nothing else
		const auto conversation = id == 0x205F ? nullptr : host.Find(id);
		if (id == 0x205F || (conversation && conversation->number == 0x213D))
			return;
	}
	if (offersNext) { // 0x6BC950
		offersNext = false;
		if (!commentary)
			return;
		offered = id;
		triggered = false;
		if (runner && runner->IsCommentary())
			Finish();
		return;
	}
	queue.push_back(id);
	if (runner && runner->IsCommentary())
		runner->End();
}

void Briefings::Stop(uint32_t id) {
	const auto it = std::find(queue.begin(), queue.end(), id);
	if (it != queue.end())
		queue.erase(it);
	if (runner && current == id)
		runner->End();
}

void Briefings::Trigger() {
	if (!offered || !host.UsesCommentary())
		return;
	if (triggered) {
		triggered = false;
		Stop(offered);
	} else {
		Play(offered);
		triggered = true;
	}
}

void Briefings::Finish() { // 0x6BC7C0
	heard.insert(current);
	runner->End();
	runner = nullptr;
	current = 0;
}

void Briefings::Update(float seconds) {
	if (const auto running = runner) { // actions can end it
		if (running->Update(seconds) || runner != running)
			return;
		if (current == offered && triggered) { // it is over, not stopped
			offered = 0;
			triggered = false;
		}
		Finish();
		return;
	}
	if (queue.empty())
		return;
	const uint32_t id = queue.front();
	queue.pop_front();
	const auto conversation = host.Find(id);
	if (!conversation || conversation->kind != Conversation::Briefing)
		return host.Missing("a briefing that is not loaded");
	current = id;
	runner = std::make_shared<ConversationRunner>(host, conversation);
}

void Briefings::Reset() {
	if (runner)
		runner->End();
	runner = nullptr;
	queue.clear();
	heard.clear();
	current = offered = 0;
	offersNext = triggered = false;
}
