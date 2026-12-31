#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>
#include "cdcMath/Math.h"

class Instance;
namespace cdc { class FacePlayer; class Speech; }

// The short lines that people say when something happens to them or around them. The table is
// data of their object, which people of a kind share. Read by cdcResource/CharacterData.cpp.
struct BarkTable {
	struct Condition { // the fact of the global database has a certain one of its values
		uint32_t fact, value;
	};
	struct Node {
		enum Type : int8_t { Group = 0, List = 1, Single = 2 }; // others have nothing
		int8_t type = -1;
		// Of a group: who it is for, -1 for all
		int16_t voice = -1;
		int8_t city = -1;
		uint32_t firstChild = 0, numChildren = 0; // nodes
		// Of a line
		float interval = 0.f; // seconds until it should be used again
		int8_t weight = 0;
		uint32_t firstCondition = 0, numConditions = 0;
		uint32_t firstSound = 0, numSounds = 0; // ids. The sounds of a list are said one after the other
	};
	struct Bark {
		uint32_t event; // number of its name in the global database
		float interval, commonInterval; // seconds between two of one person, and of all
		int8_t priority; // the lower the more important
		int8_t chance; // percent
		uint32_t node;
	};
	std::vector<Bark> barks;
	std::vector<Node> nodes;
	std::vector<Condition> conditions;
	std::vector<uint32_t> sounds;
};

// When something was said last, by anybody
struct BarkHistory {
	std::unordered_map<uint32_t, float> lines; // by the first sound, when that was said
	std::unordered_map<uint32_t, float> events;
};

// Chooses what one person says. 0x7B0840, 0x68FE90, 0x690370
class BarkChooser {
	std::unordered_map<uint32_t, float> events; // when
	uint32_t lastEvent = ~0u, lastNode = 0, lastSound = 0;

	struct Search;
	bool GoesOn(const Search& search, const BarkHistory& history, float now) const;
public:
	struct Speaker {
		int32_t voice = -1, city = -1; // -1 fits everything
		const BarkTable::Bark *speaking = nullptr; // the bark that is still heard
	};
	using Fits = std::function<bool(const BarkTable::Condition&)>;
	using Random = std::function<uint32_t(uint32_t)>; // a number below the argument

	// The id of the sound, 0 for silence. `bark` is what it belongs to.
	uint32_t Choose(const BarkTable& table, uint32_t event, const Speaker& speaker, BarkHistory& history, float now,
		const Fits& fits, const Random& random, const BarkTable::Bark *&bark);
};

// Makes a person say something about an event. False if they have nothing to say or it is not the time
bool BARK_Say(Instance *person, uint32_t event);
// Talks to the person that the player looks at, if somebody is close enough
bool BARK_TalkTo(const Instance *player, cdc::VectorArg eyes, cdc::VectorArg direction);
// A line of a conversation with its movement of the face. Meanwhile the person says nothing else.
// False if nobody of that kind can say it
bool BARK_SayLine(Instance *person, uint32_t sound);
bool BARK_IsSayingLine(uint32_t person);
bool BARK_IsSpeaking(uint32_t person); // also the usual
void BARK_StopLine(uint32_t person);
// Lets a voice come from the head of somebody and move their face
// `face` is for people without an animation component, and may be null
void BARK_Speak(Instance *person, const std::shared_ptr<cdc::Speech>& speech, cdc::FacePlayer *face = nullptr);
void BARK_Follow(const Instance *person, cdc::Speech& speech); // each frame
void BARK_Update(float seconds); // voices follow the heads
