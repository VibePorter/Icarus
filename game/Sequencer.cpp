#include <algorithm>
#include <bit>
#include "Sequencer.h"

using Graph = cdc::SequencerGraph;
using Condition = Graph::Condition;
using Type = Graph::Node::Type;

static uint32_t instanceAt(const Graph& graph, uint32_t index) { // 0x6D8750
	return index < graph.instances.size() ? graph.instances[index] : 0;
}

void Sequencer::Start(uint32_t id) {
	auto graph = host.Find(id);
	if (!graph)
		return;
	if (graph->hasCooldown && std::any_of(cooldowns.begin(), cooldowns.end(), [&](auto& c) { return c.id == id; }))
		return;
	for (auto& runner : running)
		if (runner->id == id && !runner->stopped)
			return;
	auto runner = std::make_shared<Runner>();
	runner->id = id;
	runner->graph = graph;
	for (auto& data : graph->nodes) {
		Node node;
		node.enabled = !data.startsDisabled;
		runner->nodes.push_back(node);
	}
	running.push_front(runner);
	if (graph->script)
		runner->script = host.CreateScript(graph->script);
	// Also to itself: entries that wait for the start of their own graph are how most begin
	Send([id](const Graph&, const Condition& c) { return c.kind == Condition::Graph && c.args[0] == id && c.args[1] == 0; });
}

void Sequencer::Stop(uint32_t id) {
	for (auto& runner : running)
		if (runner->id == id) {
			runner->stopped = true;
			return;
		}
}

void Sequencer::Pause(uint32_t id, bool paused) {
	for (auto& runner : running)
		if (runner->id == id) {
			runner->paused = paused;
			return;
		}
}

bool Sequencer::IsPlaying(uint32_t id) const {
	return std::any_of(running.begin(), running.end(), [&](auto& runner) { return runner->id == id; });
}

void Sequencer::Reset() {
	running.clear();
	cooldowns.clear();
}

// To the entries, then to the steps, which win if both fit
bool Sequencer::Offer(Runner& runner, const Matches& matches) {
	const Graph& graph = *runner.graph;
	if (runner.finished)
		return false;
	bool any = false;
	for (size_t i = 0; i < graph.nodes.size(); i++)
		if (graph.nodes[i].type == Type::Entry && matches(graph, graph.nodes[i].trigger)) {
			any = true;
			if (runner.nodes[i].enabled)
				runner.next = int32_t(i);
		}
	if (runner.current >= 0 && graph.nodes[runner.current].type == Type::Steps)
		for (auto& exit : graph.nodes[runner.current].exits)
			if (matches(graph, exit.condition)) {
				any = true;
				runner.next = exit.target < graph.nodes.size() ? int32_t(exit.target) : -1;
			}
	return any;
}

bool Sequencer::Send(const Matches& matches) {
	bool any = false;
	for (auto& runner : running)
		any |= Offer(*runner, matches);
	return any;
}

void Sequencer::SendSymbol(uint32_t id, uint16_t symbol) { // 0x6BB6D0
	for (auto& runner : running)
		if (runner->id == id)
			Offer(*runner, [symbol](const Graph&, const Condition& c) { return c.kind == Condition::Symbol && c.args[0] == symbol; });
}

bool Sequencer::Reaction(uint32_t instance, uint32_t reaction) { // 0x6D98A0
	return Send([=](const Graph& graph, const Condition& c) {
		if (c.kind != Condition::Reaction)
			return false;
		auto& link = graph.reactions[c.args[0]];
		return link.instance == instance && link.number == reaction;
	});
}

bool Sequencer::Talk(uint32_t person, bool& usual) { // 0x6D9950
	usual = false;
	return Send([&](const Graph& graph, const Condition& c) {
		if (c.kind != Condition::TalkedTo || c.args[1] != 0 || instanceAt(graph, c.args[0]) != person)
			return false;
		usual |= uint8_t(c.args[2]) != 0;
		return true;
	});
}

bool Sequencer::BarkEnded(uint32_t person, uint32_t event) { // 0x6D9A40
	return Send([=](const Graph& graph, const Condition& c) {
		return c.kind == Condition::BarkEnded && c.args[1] == event && instanceAt(graph, c.args[0]) == person;
	});
}

bool Sequencer::TalkEnded(uint32_t talk) {
	return Send([=](const Graph& graph, const Condition& c) {
		return c.kind == Condition::LineEnded && c.args[1] == 0 && instanceAt(graph, c.args[0]) == talk;
	});
}

bool Sequencer::Video(uint32_t id, uint32_t event) { // 0x6D9B00
	return Send([=](const Graph&, const Condition& c) {
		return c.kind == Condition::Movie && c.args[2] == event && (!c.args[0] || c.args[0] == id);
	});
}

bool Sequencer::Cinematic(uint32_t index, uint32_t unit, uint32_t event, uint32_t frame) { // 0x6D9C60
	return Send([=](const Graph& graph, const Condition& c) {
		if (c.kind != Condition::Cinematic || c.args[1] != event)
			return false;
		auto& cinematic = graph.cinematics[c.args[0]];
		return cinematic.index == index && cinematic.unit == unit && (event != Graph::CinematicFrame || frame >= c.args[2]);
	});
}

bool Sequencer::CanSkip(uint32_t index, uint32_t unit) const {
	return std::none_of(running.begin(), running.end(), [&](auto& runner) {
		const Graph& graph = *runner->graph;
		const int32_t node = runner->next >= 0 ? runner->next : runner->current;
		if (runner->finished || runner->stopped || node < 0 || graph.nodes[node].type != Type::Steps)
			return false;
		bool frame = false, end = false;
		for (auto& exit : graph.nodes[node].exits) {
			auto& c = exit.condition;
			if (c.kind != Condition::Cinematic || graph.cinematics[c.args[0]].index != index || graph.cinematics[c.args[0]].unit != unit)
				continue;
			frame |= c.args[1] == Graph::CinematicFrame;
			end |= c.args[1] == Graph::CinematicEnded || c.args[1] == Graph::CinematicSkipped;
		}
		return frame && !end;
	});
}

bool Sequencer::Waits(const Matches& matches) const {
	return std::any_of(running.begin(), running.end(), [&](auto& runner) {
		const Graph& graph = *runner->graph;
		const int32_t node = runner->next >= 0 ? runner->next : runner->current;
		return !runner->finished && !runner->stopped && node >= 0 && graph.nodes[node].type == Type::Steps &&
			std::any_of(graph.nodes[node].exits.begin(), graph.nodes[node].exits.end(), [&](auto& exit) { return matches(graph, exit.condition); });
	});
}

Sequencer::Saved Sequencer::Save() const {
	Saved saved;
	saved.cooldowns = cooldowns;
	for (auto& runner : running)
		if (!runner->stopped)
			saved.graphs.push_back({runner->id, runner->nodes, runner->current, runner->next, runner->entry, runner->finished, runner->paused});
	return saved;
}

void Sequencer::Restore(const Saved& saved) {
	const auto started = std::move(running); // when the level was loaded
	running.clear();
	cooldowns = saved.cooldowns;
	for (auto& from : saved.graphs) {
		auto graph = host.Find(from.id);
		if (!graph || graph->nodes.size() != from.nodes.size())
			continue;
		auto runner = std::make_shared<Runner>();
		runner->id = from.id;
		runner->graph = graph;
		runner->nodes = from.nodes;
		runner->current = from.current, runner->next = from.next, runner->entry = from.entry;
		runner->finished = from.finished, runner->paused = from.paused;
		for (auto& other : started)
			if (other->id == from.id && other->graph == graph)
				runner->script = std::move(other->script);
		if (graph->script && !runner->script)
			runner->script = host.CreateScript(graph->script);
		running.push_back(runner);
	}
	for (auto& runner : std::list(running)) {
		const Graph& graph = *runner->graph;
		if (runner->current < 0 || graph.nodes[runner->current].type != Type::Steps)
			continue;
		for (auto& exit : graph.nodes[runner->current].exits)
			if (auto& c = exit.condition; c.kind == Condition::Cinematic && c.args[1] == Graph::CinematicLoaded) {
				Graph::Action load; // what it waits for went with the level
				load.kind = Graph::Action::Cinematic;
				load.args[0] = c.args[0];
				load.args[1] = 4;
				host.Act(graph, load);
			}
	}
}

bool Sequencer::Unit(uint32_t number, Graph::UnitEvent event) { // 0x6D9BD0
	return Send([=, this](const Graph& graph, const Condition& c) {
		return c.kind == Condition::Unit && c.args[2] == event &&
			(!uint8_t(c.args[0] >> 16) || instanceAt(graph, c.args[1]) == host.SpawnPoint()) &&
			(!uint16_t(c.args[0]) || uint16_t(c.args[0]) == number);
	});
}

void Sequencer::Enable(Runner& runner, const std::vector<Graph::Enable>& entries, bool chainEnded) { // 0x6D86A0
	for (auto& entry : entries)
		if (entry.node < runner.nodes.size() && runner.graph->nodes[entry.node].type == Type::Entry)
			runner.nodes[entry.node].enabled = chainEnded ? entry.mode == 0 : entry.mode == 1;
}

void Sequencer::ChainEnded(Runner& runner) { // 0x6DB450, of the entry that began it
	if (runner.entry < 0)
		return;
	Node& node = runner.nodes[runner.entry];
	if (node.once)
		return;
	node.enabled = true;
	Enable(runner, runner.graph->nodes[runner.entry].entries, true);
}

void Sequencer::Leave(Runner& runner) {
	auto& data = runner.graph->nodes[runner.current];
	if (data.type == Type::Entry)
		Enable(runner, data.entries, false); // 0x6DB430
}

void Sequencer::Enter(Runner& runner, int32_t index) { // 0x6D8B00
	const Graph& graph = *runner.graph;
	const bool isEntry = index >= 0 && graph.nodes[index].type == Type::Entry;
	if (runner.current >= 0) {
		Leave(runner);
		if (index < 0 || isEntry) {
			ChainEnded(runner);
			runner.entry = index;
		}
	} else if (index >= 0) {
		runner.entry = isEntry ? index : -1;
	}
	runner.current = index;
	if (index < 0)
		return;
	if (isEntry) { // 0x6DB400
		if (graph.hasCooldown &&
			std::none_of(cooldowns.begin(), cooldowns.end(), [&](auto& c) { return c.id == runner.id; }))
			cooldowns.push_back({runner.id, graph.cooldown});
		runner.nodes[index].enabled = false;
		runner.nodes[index].once = graph.nodes[index].once;
	} else if (graph.nodes[index].type == Type::Steps) {
		StartSteps(runner, index);
	}
}

void Sequencer::StartSteps(Runner& runner, uint32_t index) { // 0x6DAF70
	const auto graph = runner.graph; // actions can end it
	auto& data = graph->nodes[index];
	Node& node = runner.nodes[index];
	node.instant = node.timed = -1;
	for (size_t i = 0; i < data.exits.size(); i++) {
		auto& c = data.exits[i].condition;
		bool fits = c.kind == Condition::Always;
		if (c.kind == Condition::Timer) {
			const float seconds = host.Random(std::bit_cast<float>(c.args[0]), std::bit_cast<float>(c.args[1]));
			if (node.timed < 0 || seconds < node.left) {
				node.timed = int32_t(i);
				node.left = seconds;
			}
		} else if (c.kind == Condition::Variable && c.args[2] <= 1) {
			const bool isInt = c.args[2] == 1;
			if (c.args[0] == 0)
				fits = isInt ? uint32_t(host.GetInt(c.args[1])) == c.args[3] : uint8_t(host.GetBool(c.args[1])) == uint8_t(c.args[3]);
			else if (c.args[0] == 1)
				fits = isInt ? graph->variables[c.args[1]] == c.args[3] : uint8_t(graph->variables[c.args[1]]) == uint8_t(c.args[3]);
		}
		if (fits && node.instant < 0)
			node.instant = int32_t(i);
	}
	for (auto& action : data.actions)
		Act(runner, action);
}

void Sequencer::Act(Runner& runner, const Graph::Action& action) { // 0x6DAD00
	using Action = Graph::Action;
	switch (action.kind) {
	case Action::EnableEntries:
		Enable(runner, action.entries, false);
		return;
	case Action::Once: // the entry that led here cannot be used again
		if (runner.entry >= 0)
			runner.nodes[runner.entry].once = action.args[0] != 1;
		return;
	case Action::Finish:
		runner.finished = true;
		return;
	case Action::Graph:
		if (action.args[1] == 0)
			return Start(action.args[0]);
		if (action.args[1] == 2)
			return SendSymbol(action.args[0], uint16_t(action.args[2]));
		if (action.args[1] == 1) {
			if (action.args[0] == runner.id)
				runner.finished = true;
			else
				Stop(action.args[0]);
		}
		return;
	case Action::SetVariable:
		return host.SetVariable(action);
	case Action::CallScript:
		if (runner.script)
			host.Call(*runner.script, runner.graph->functions[action.args[0]], action.values);
		return;
	case Action::Comment:
		return;
	}
	host.Act(*runner.graph, action);
}

bool Sequencer::Update(Runner& runner, float seconds) { // 0x6D8B70
	if (runner.stopped || host.Find(runner.id) != runner.graph)
		return false;
	Offer(runner, [this](const Graph& graph, const Condition& c) { // 0x6D9E50, asked each time
		if (c.kind == Condition::Cinematic) // 0x6D935E
			return c.args[1] == Graph::CinematicLoaded && host.CinematicLoaded(graph.cinematics[c.args[0]]);
		if (c.kind != Condition::Unit)
			return false;
		return c.args[2] == Graph::AllLoaded ? host.AllLoaded() :
			c.args[2] == Graph::InstanceExists && host.InstanceExists(instanceAt(graph, c.args[1]));
	});
	const auto enterNext = [&] {
		const int32_t next = runner.next;
		Enter(runner, next);
		if (runner.next == next)
			runner.next = -1;
	};
	if (runner.next >= 0)
		enterNext();
	if (runner.current < 0)
		return true;

	auto& data = runner.graph->nodes[runner.current];
	Node& node = runner.nodes[runner.current];
	int32_t exit = -1;
	if (data.type == Type::Entry) { // 0x6DB470
		exit = data.exits.empty() ? -1 : 0;
	} else if (data.type == Type::Steps) { // 0x6DB340
		if (runner.finished)
			return false;
		exit = node.instant;
		if (exit < 0 && node.timed >= 0 && (node.left -= seconds) < 0.f)
			exit = node.timed;
		const bool waits = std::any_of(data.exits.begin(), data.exits.end(), [](auto& exit) {
			return exit.condition.kind != Condition::Always && exit.condition.kind != Condition::Variable;
		});
		if (exit < 0 && waits)
			return true;
	}
	if (exit >= 0) {
		runner.next = data.exits[exit].target < runner.nodes.size() ? int32_t(data.exits[exit].target) : -1;
		enterNext();
	} else {
		Leave(runner);
		ChainEnded(runner);
		runner.entry = runner.current = -1;
	}
	return true;
}

void Sequencer::Update(float seconds) {
	for (auto it = running.begin(); it != running.end();) {
		const auto runner = *it;
		if (runner->paused || Update(*runner, seconds)) {
			++it;
			continue;
		}
		it = running.erase(it);
		const uint32_t id = runner->id;
		Send([id](const Graph&, const Condition& c) { return c.kind == Condition::Graph && c.args[0] == id && c.args[1] == 1; });
	}
	std::erase_if(cooldowns, [&](Cooldown& c) { return c.left >= 0.f && (c.left -= seconds) <= 0.f; });
}
