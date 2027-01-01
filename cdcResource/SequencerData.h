#pragma once
#include <cstdint>
#include <vector>

namespace cdc {

struct SectionRecord;

// A sequencer graph: what happens in a level one after the other, and what each step waits for.
// Owned on both widths, nothing points into the payload.
struct SequencerGraph {
	static constexpr uint32_t none = ~0u;
	// A game variable: the id of its data, or on x86 its address if the resource system put it there. 0 if absent
	using Variable = uint32_t;

	// The words depend on the kind. An index refers to `instances` unless it says otherwise.
	struct Condition {
		enum Kind : uint32_t {
			Always = 0,
			Trigger = 1, // index, action, 0 or 1, index of the other one
			Timer = 2, // two floats, a random time between them in seconds
			LineEnded = 4, // index, 0. The conversation that this instance stands for
			Reaction = 10, // index of `reactions`
			Symbol = 11, // sent by scripts and graphs
			TalkedTo = 12, // index, 0 or 1, whether the person also says the usual
			BarkEnded = 13, // index, event
			Graph = 14, // id of its data, 0 started or 1 ended
			Movie = 15, // id or 0 for any, nothing, VideoEvent
			Unit = 17, // number or 0 for any and in the upper half whether to look at the spawn point, index, UnitEvent
			Variable = 18, // 0 game or 1 `variables`, Variable or index, 0 bool or 1 int, value
			Cinematic = 19, // index of `cinematics`, CinematicEvent, frame that is reached
		};
		uint32_t kind = Always;
		uint32_t args[4] {};
	};
	enum VideoEvent : uint32_t { VideoStarted = 0, VideoEnded = 1, VideoSkipped = 2 };
	enum CinematicEvent : uint32_t { CinematicStarted = 0, CinematicFrame = 1, CinematicEnded = 2, CinematicSkipped = 3, CinematicLoaded = 4 };
	enum UnitEvent : uint32_t { Loaded = 0, StreamedIn = 1, Unloaded = 2, AllLoaded = 3, InstanceExists = 4 };

	struct Enable { uint32_t node, mode; };
	struct Argument { // of a script function
		enum Kind : uint32_t { Byte = 0, Half = 1, Int = 2, Bool = 3, Enum = 4, Float = 5 }; // others are pointers
		uint32_t kind = 0, value = 0;
		bool isVariable = false;
		Variable variable = 0; // that has the value instead
	};
	struct Action {
		enum Kind : uint32_t {
			Line = 0, // index, 0 start, 1 stop, 2 leave or 3 resume. The conversation of that instance
			EnableEntries = 1,
			Once = 2, // 1 if the entry can be used again after all
			Finish = 3,
			Route = 4, // index, for which state (see Patrol.h), unit and in the upper half the set, its node. 0xFFFFFFFF for none
			Bark = 10, // index, event
			Command = 12, // index of `commands`
			Graph = 13, // id, 0 start, 1 stop or 2 send a symbol, symbol
			SetVariable = 14, // Variable, operation, value
			CallScript = 15, // index of `functions`
			Comment = 17,
			Video = 18, // id
			Briefing = 19, // id, 0 play, 1 stop or 2 offer the next one, see Briefings
			Person = 20, // index, 0 turn to somebody, 1 remove, 2, 3 walk; index of whom to turn to or ThePlayer
			Cinematic = 21, // index of `cinematics`, 0 start, 1 stop, 2, 3 skip, 4 load, 5 with an instance or 6, index of the instance
			Player = 22, // PlayerCommand, its argument
			Instance = 23, // index, 0 show or hide, 1 add, 2 remove, 3 of a person; whether to show it
			Screen = 24, // ScreenCommand, whether to show, mute or make black, for fades their seconds
		};
		static constexpr uint32_t ThePlayer = 0xFFFFFFFE; // in place of an index
		enum PlayerCommand : uint32_t {
			MoveTo = 0, // where an instance is, its index
			Protect = 2, // from harm
			Input = 3, // whether the player has it
			Visible = 4,
			ResetEffects = 8,
			ResetActions = 11,
		};
		enum ScreenCommand : uint32_t { Fade = 0, Dismiss = 1, Hud = 2, Message = 3, Mute = 4 };
		uint32_t kind = Comment;
		uint32_t args[4] {};
		std::vector<Enable> entries;
		std::vector<Argument> values;
	};
	struct Exit {
		uint32_t target = 0; // node
		Condition condition;
	};
	struct Node {
		enum Type : uint8_t { Unknown, Entry, Steps };
		Type type = Unknown;
		std::vector<Exit> exits;
		// Of an entry
		Condition trigger;
		std::vector<Enable> entries;
		bool once = false, startsDisabled = false;
		// Of steps
		std::vector<Action> actions;
	};
	struct Link { uint32_t instance, number; }; // of an uber object

	struct Cinematic { uint32_t index, unit; }; // in the list of that level

	uint32_t script = 0; // id of the type of its own script, or 0
	std::vector<uint16_t> functions; // symbols of their names
	std::vector<uint32_t> instances; // ids
	std::vector<Link> commands, reactions; // handlers and reactions of UberObjectProp
	std::vector<Cinematic> cinematics;
	std::vector<uint32_t> variables;
	bool hasCooldown = false; // cannot start again for some time, or ever
	float cooldown = 0.f;
	std::vector<Node> nodes;
};

// False if it is malformed. On x86 blocks of other resources have no known size, but those of a
// graph are all in its own, whose `size` is checked.
bool readSequencer(const SectionRecord& record, uintptr_t address, uint32_t size, SequencerGraph& out);

}
