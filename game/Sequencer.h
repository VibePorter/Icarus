#pragma once
#include <cstdint>
#include <functional>
#include <list>
#include <memory>
#include <vector>
#include "cdcResource/SequencerData.h"

// Runs sequencer graphs like the 32-bit DXHRDC.exe (manager 0x6BAB00, graph 0x6D8500).
//
// Entries of a graph wait side by side. When what one waits for happens, the graph goes there and on
// to the steps behind it, which replaces the steps that it was at. Steps do their actions at once and
// go on when one of their exits fits. A graph stays when it has nothing to do, until something ends it.

// The scripts of graphs, from the host
class SequencerScript {
public:
	virtual ~SequencerScript() = default;
};

class SequencerHost {
public:
	using Graph = cdc::SequencerGraph;

	virtual ~SequencerHost() = default;
	// The same object as long as the resource is loaded, null if there is none
	virtual std::shared_ptr<const Graph> Find(uint32_t id) = 0;
	virtual bool GetBool(uint32_t variable) = 0;
	virtual int32_t GetInt(uint32_t variable) = 0;
	virtual void SetVariable(const Graph::Action& action) = 0;
	virtual float Random(float min, float max) = 0;
	virtual bool InstanceExists(uint32_t id) = 0;
	virtual bool AllLoaded() = 0;
	virtual bool CinematicLoaded(const Graph::Cinematic& cinematic) = 0;
	virtual uint32_t SpawnPoint() = 0; // where the player came into the level
	virtual std::unique_ptr<SequencerScript> CreateScript(uint32_t type) = 0;
	virtual uint32_t Call(SequencerScript& script, uint16_t function, const std::vector<Graph::Argument>& values) = 0; // what it returned
	// Everything else. It can use the functions of the sequencer, except Update and Reset
	virtual void Act(const Graph& graph, const Graph::Action& action) = 0;
};

class Sequencer {
public:
	using Graph = cdc::SequencerGraph;
	using Matches = std::function<bool(const Graph&, const Graph::Condition&)>;

	explicit Sequencer(SequencerHost& host) : host(host) {}

	void Start(uint32_t id); // 0x6BB510
	void Stop(uint32_t id); // 0x6BB5A0, takes effect with the next update
	void Pause(uint32_t id, bool paused); // 0x6BB5E0, 0x6BB620
	bool IsPlaying(uint32_t id) const; // 0x6BB6A0
	void Update(float seconds); // 0x6BB7E0
	void Reset();
	size_t NumRunning() const { return running.size(); }

	// Things that happen. They return whether anything waits for them, even an entry that is disabled
	bool Send(const Matches& matches);
	void SendSymbol(uint32_t id, uint16_t symbol); // to one graph
	bool Reaction(uint32_t instance, uint32_t reaction); // of an uber object
	bool Talk(uint32_t person, bool& usual); // `usual` is whether the person should also say the usual
	bool BarkEnded(uint32_t person, uint32_t event);
	bool TalkEnded(uint32_t talk); // the instance that stands for the conversation
	bool Unit(uint32_t number, Graph::UnitEvent event);
	bool Video(uint32_t id, uint32_t event);
	bool Cinematic(uint32_t index, uint32_t unit, uint32_t event, uint32_t frame);
	// Not from retail. False if a graph waits for a later frame of it and for neither its end nor a skip, and so would
	// wait for ever
	bool CanSkip(uint32_t index, uint32_t unit) const;
	// Whether a graph is at steps that have such an exit
	bool Waits(const Matches& matches) const;

private:
	struct Node {
		bool enabled = true, once = false; // of an entry
		int32_t instant = -1, timed = -1; // exits of steps
		float left = 0.f;
	};
	struct Runner {
		uint32_t id;
		std::shared_ptr<const Graph> graph;
		std::vector<Node> nodes;
		std::unique_ptr<SequencerScript> script;
		int32_t current = -1, next = -1, entry = -1; // nodes
		bool finished = false, stopped = false, paused = false;
	};
	struct Cooldown {
		uint32_t id;
		float left; // negative for ever
	};

public:
	// Where the graphs are, for a checkpoint. Members of their scripts are not in it
	class Saved {
		friend class Sequencer;
		struct Graph { uint32_t id; std::vector<Node> nodes; int32_t current, next, entry; bool finished, paused; };
		std::vector<Graph> graphs;
		std::vector<Cooldown> cooldowns;
	};
	Saved Save() const;
	// Once the data is loaded again. Replaces the graphs that run, and does not do the actions of their steps again
	void Restore(const Saved& saved);

private:
	SequencerHost& host;
	std::list<std::shared_ptr<Runner>> running; // newest first
	std::vector<Cooldown> cooldowns;

	static bool Offer(Runner& runner, const Matches& matches);
	static void Enable(Runner& runner, const std::vector<Graph::Enable>& entries, bool chainEnded);
	static void ChainEnded(Runner& runner);
	static void Leave(Runner& runner);
	void Enter(Runner& runner, int32_t node);
	void StartSteps(Runner& runner, uint32_t index);
	void Act(Runner& runner, const Graph::Action& action);
	bool Update(Runner& runner, float seconds); // false if it is over
};
