#pragma once
#include <cstdint>
#include <vector>
#include "cdc/dtp/objecttypes/uberobject.h"

// What the states of an uber object need from the engine. None of this may delete the object.
class UberObjectHost {
public:
	enum class Missing { Trigger, Command, Action, BreakEffect };

	virtual ~UberObjectHost() = default;
	virtual bool HasScript() = 0; // that handles reactions
	virtual void React(uint32_t reaction, uint32_t objectId, uint32_t user) = 0; // calls it and tells the graphs, zero is this object
	virtual void SendOutput(uint32_t output) = 0; // to linked objects
	virtual void Broadcast(uint32_t signal) = 0; // to all sections of all objects, including this one
	virtual bool Act(uint32_t section, const dtp::UberObjectProp::Action& action) = 0; // false if not supported
	virtual void PlayAnimation(uint32_t section, uint32_t animation) = 0; // once
	virtual float AnimationLength(uint32_t section, uint32_t animation) = 0; // in seconds
	virtual int32_t RandomPercent() = 0; // 0 to 99
	virtual uint32_t HiddenGroups(uint32_t) { return 0; } // parts of the model of a section, see cdcRender/DrawGroups.h
	virtual void SetHiddenGroups(uint32_t, uint32_t) {}
	virtual bool IsProtected() { return false; } // by the level, from all damage
	virtual void Report(Missing what, uint32_t kind) = 0; // something that isn't implemented was skipped
};

// The states of the sections of an uber object, for example a door and its lock.
//
// A section is in one of its states, or between two while a transition lasts. Transitions start
// by themselves, for example after some time, or because of an event. An event of the object is a
// list of commands for its sections, and scripts and linked objects send them. States run actions
// when they are entered and left. The behavior is that of the 32-bit DXHRDC.exe (0x4F3E10 enters a
// state, 0x4F31B0 starts a transition), including what happens if one leads to another.
//
// `prop` has to stay valid. Indices in it are checked here, its arrays aren't.
class UberObjectState {
public:
	using Prop = dtp::UberObjectProp;

	UberObjectState(const Prop& prop, UberObjectHost& host);

	void Process(float seconds); // the first one enters the initial states
	void Event(uint32_t handler);
	void SendStartEvents(const uint32_t *events, uint32_t count); // before the first update, later calls do nothing
	bool Test(uint32_t query) const; // one of those for scripts
	void Signal(uint32_t signal); // from Broadcast
	enum ScreenTrigger : uint32_t { ScreenClosed = 0x14, CodeValid = 0x15, ReaderClosed = 0x15, StartHacking = 0x1A };
	enum ElevatorTrigger : uint32_t { MotionEnded = 0x27, CallDown = 0x28, CallUp = 0x29, OpenDoor = 0x2C, CloseDoor = 0x2D };
	void SendTrigger(uint32_t section, uint32_t trigger); // 0x4F3400
	void Message(const char *name); // to all sections, for example the choice in a menu
	void RemoveSection(uint32_t section);

	// Something hits a section. The amount already has the resistance of the object in it, and `parts` are the
	// bits of body parts that were hit. Health is that of the whole object, of the section, or both. 0x710070
	struct Damage { float amount; uint32_t type; uint32_t parts = 0; bool byPlayer = false; };
	void Hurt(uint32_t section, const Damage& damage);
	void Break(const Prop::BreakStage *stage); // all sections that have it and are not broken. 0x70C600
	bool IsBroken(uint32_t section) const { return sections[section].broken; }
	float Health() const { return health; }
	float Health(uint32_t section) const { return sections[section].health; }
	bool CanBeHurt() const; // whether anything has health and no step 0x4B protects it. 0x78B9C0
	static bool Fits(const Prop::BreakStage& stage, const Damage& damage, float before, float now, uint32_t hiddenGroups); // 0x704630

	// The transition that starts if the player uses the section now, -1 if there is none. It says
	// which input the player has to press.
	int32_t FindUse(uint32_t section) const;
	void Use(uint32_t section, int32_t transition, uint32_t user); // `user` is the id of an instance
	const Prop::Use *GetUse(uint32_t section) const; // null if it is not for the player

	const Prop& GetProp() const { return prop; }
	uint32_t NumQueries() const { return prop.numQueries; }
	bool HasSection(int32_t section) const { return section >= 0 && section < int32_t(sections.size()) && sections[section].present; }
	int32_t GetState(uint32_t section) const { return sections[section].state; } // -1 if it's in none
	int32_t GetTransition(uint32_t section) const { return sections[section].transition; } // -1 if there is none
	uint32_t GetFlags(uint32_t section) const { return sections[section].flags; }

private:
	struct Section {
		int32_t state = -1;
		int32_t transition = -1;
		int32_t queuedState = -1;
		int32_t queuedTransition = -1;
		uint32_t flags = 0;
		float time = 0.f; // in this state
		float animation = 0.f; // the transition waits for the rest of it
		uint32_t user = ~0u; // the last one
		uint8_t depth = 0; // of states that lead to others at once
		bool started = false; // entered the initial state
		bool ready = true; // otherwise it is changing, and further changes are queued
		bool present = true;
		bool due = false; // the transition ends in this update
		bool itemKnown = true; // see trigger 0x1D
		uint16_t played = 0xFFFF; // the last animation of a transition
		float health = 0.f;
		bool broken = false; // it has no state any more
		float removal = -1.f; // seconds until it goes, if not negative
		uint32_t hiddenGroups = 0; // only in checkpoints
	};

public:
	// For checkpoints. Restoring shows the states, but does not tell scripts and other objects about them again
	struct Saved { std::vector<Section> sections; uint32_t reacted = 0; bool sentStartEvents = false; float health = 0.f; bool isInvulnerable = false; std::vector<uint32_t> ranStages; };
	Saved Save() const;
	void Restore(const Saved& saved); // of the same object

private:

	const Prop& prop;
	UberObjectHost& host;
	std::vector<Section> sections;
	uint32_t reacted = 0; // bits of reactions that happen only once
	bool sentStartEvents = false;
	float health = 0.f; // of the whole object
	bool isInvulnerable = false; // 7C, step 0x4B
	std::vector<uint32_t> ranStages; // 80, most effects of a stage happen only once

	const Prop::BreakStage *StageOf(const Prop::Action& action) const;
	void Break(uint32_t s, const Prop::BreakStage& stage);
	void Run(uint32_t s, const Prop::BreakEffect& effect, bool isFirst);
	const Prop::State& StateOf(uint32_t s) const { return prop.sectionList[s].states[sections[s].state]; }
	bool Holds(const Prop::Query *query) const;
	bool FlagsMatch(uint32_t s, const Prop::Transition& t) const;
	bool FlagsAllow(uint32_t s, const Prop::Transition& t); // and the chance does
	bool Fires(uint32_t s, const Prop::Transition& t);
	void Start(uint32_t s);
	void EnterState(uint32_t s, int32_t state);
	void LeaveState(uint32_t s);
	void StartTransition(uint32_t s, int32_t transition);
	void EndTransition(uint32_t s);
	void ProcessQueue(uint32_t s);
	void CheckTransitions(uint32_t s);
	void Trigger(uint32_t s, uint32_t trigger, const uint32_t *signal);
	void SetFlag(uint32_t s, uint32_t bit, bool value);
	void Command(const Prop::Command& command);
	void Act(uint32_t s, const Prop::Action& action);
	void Act(uint32_t s, const Prop::Action *actions, uint32_t count, const Prop::ConditionalAction *conditional, uint32_t numConditional);
	void React(uint32_t kind, int32_t section, int32_t subject, uint32_t user, uint32_t bit = 0, bool value = false);
};
