#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace cdc {

struct SectionRecord;

// A conversation or a briefing, which somebody holds over the radio: a graph of lines and other steps.
// Owned on both widths, nothing points into the payload.
struct Conversation {
	static constexpr uint32_t none = ~0u;
	enum Kind : uint32_t { Talk = 1, Social = 2, Briefing = 3 };

	struct Line {
		uint32_t speaker = 0; // id of a profile, whose first half word is the text with the name
		float delay = 0.f; // seconds before it
		uint32_t sound = 0; // id or 0
		uint16_t text = 0xFFFF; // 0xFFFF if it has none
		// Only of a Speech
		uint32_t role = 0; // who speaks, see TalkData
		bool byPlayer = false; // instead
		bool waits = true; // until it was said
		bool isBark = false; // it has no sound of its own but an event, which is not read
		bool hasAnimation = false; // which is not read
	};
	struct Query {
		enum Kind : uint32_t { Objective = 2 }; // id, 0 equal or 1 not, state. The others are not read
		uint32_t kind = 0;
		uint32_t args[3] {};
		uint32_t then = 0; // how the next one is added: 1 and, 2 or
	};
	struct Action {
		enum Kind : uint32_t { // numbers differ from those of SequencerGraph, the data does not
			Graph = 10, // id, 0 start, 1 stop or 2 send a symbol, symbol
			SetVariable = 11, // variable, operation, value
			Comment = 13,
			Briefing = 15, // id, 0 play, 1 stop or 2 offer the next one
		};
		uint32_t kind = Comment;
		uint32_t args[3] {};
	};
	struct Function {
		enum Returns : uint32_t { Bool = 3, Int = 4, Void = 7 };
		uint16_t name = 0; // symbol
		uint32_t returns = Void;
	};
	struct Test { // of the variable of a SmartScript
		enum Compare : uint32_t { Less, LessOrEqual, Equal, NotEqual, Greater, GreaterOrEqual };
		uint32_t compare = Equal, value = 0;
		uint32_t then = 0; // how the next one is added, like in Query
	};
	struct Option { // of a Choice
		enum Place : uint32_t { Right, Up, Left, Down, numPlaces }; // 4 is for social augmentations
		uint32_t place = Right;
		uint16_t label = 0, text = 0; // short and long one, 0 if there is none
		std::string name; // for the authors, but some have nothing else
		enum Condition : uint32_t { Always = 0, Returns = 3, Fits = 4 }; // the others are not read
		uint32_t condition = Always; // why it is there
		uint32_t function = none; // index of `functions`. It has to return true
		std::vector<Query> queries;
	};
	struct Exit {
		uint32_t target = none; // node
		uint32_t value = 0, second = 0; // what it is for, depends on the node
		std::vector<Test> tests; // only of a SmartScript
		Option option; // only of a Choice
	};
	struct Node {
		enum Type : uint8_t { Unknown, Line, Delay, Random, Query, Actions, Call, SmartScript, Choice,
			Speech, // a line in a talk
			Shown }; // something that is seen or that people feel, not read
		enum Value : uint32_t { Float, Int, Bool };
		Type type = Unknown;
		std::string name; // of its type
		std::vector<Exit> exits;
		Conversation::Line line;
		float delay = 0.f; // seconds
		std::vector<Conversation::Query> queries;
		std::vector<Action> actions;
		uint32_t function = 0; // index of `functions`
		uint32_t numArguments = 0; // which are not read
		uint32_t variable = 0; // id, or 0 if a SmartScript has a value of its own, which none in retail does
		uint32_t variableType = Float; // Value
	};

	uint32_t kind = 0;
	uint16_t symbol = 0; // its name for scripts
	uint16_t number = 0;
	uint32_t script = 0; // id of the type of its own script, or 0
	std::vector<Function> functions;
	uint32_t first = 0; // node
	std::vector<Node> nodes;
};

// What an instance knows about the conversation that it stands for
struct TalkData {
	struct Person { uint32_t instance, role; };
	uint32_t conversation = 0; // id, or on x86 its address if the resource system put it there
	std::vector<Person> people; // empty if it does not say who
};
bool readTalk(const SectionRecord& record, uintptr_t address, TalkData& out); // false if it is malformed

// False if it is malformed, see readSequencer
bool readConversation(const SectionRecord& record, uintptr_t address, uint32_t size, Conversation& out);

}
