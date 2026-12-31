#pragma once
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <vector>
#include "Sequencer.h"
#include "cdcResource/ConversationData.h"

// Runs conversations like the 32-bit DXHRDC.exe (graph 0x6C3C50, briefings 0x6BD310)

class ConversationHost {
public:
	using Conversation = cdc::Conversation;

	virtual ~ConversationHost() = default;
	virtual std::shared_ptr<const Conversation> Find(uint32_t id) = 0; // null if there is none
	virtual bool UsesCommentary() = 0; // the option of the player
	virtual bool IsDeveloper(uint32_t speaker) = 0; // whose lines are commentary
	virtual void Say(const Conversation::Line& line) = 0;
	virtual bool IsSpeaking() = 0; // the line that was said last
	virtual void StopSpeaking() = 0;
	virtual uint32_t Random(uint32_t count) = 0; // less than count
	virtual int32_t ObjectiveState(uint32_t id) = 0;
	virtual bool GetBool(uint32_t variable) = 0;
	virtual int32_t GetInt(uint32_t variable) = 0;
	virtual std::unique_ptr<SequencerScript> CreateScript(uint32_t type) = 0;
	virtual uint32_t Call(SequencerScript& script, uint16_t function) = 0; // what it returned
	// It can use the functions of Briefings, except Update and Reset
	virtual void Act(const Conversation::Action& action) = 0;
	virtual void Missing(const char *what) = 0; // the conversation ends or goes on without it
};

class ConversationRunner {
public:
	using Conversation = cdc::Conversation;

	// It begins at the node `from`, or where it always does
	ConversationRunner(ConversationHost& host, std::shared_ptr<const Conversation> conversation, uint32_t from = Conversation::none);
	bool Update(float seconds); // false if it is over
	void End(); // takes effect with the next update, but its line stops at once
	bool IsCommentary() const { return commentary; } // so far

	// The Choice that waits for the player, or null. An option has to be active to be accepted
	const std::vector<const Conversation::Exit*> *Options() const { return choosing && !ended ? &offered : nullptr; }
	uint32_t ActiveOption() const { return active; } // place, or none
	void Activate(uint32_t place); // nothing changes if there is no such option
	uint32_t Place() const { return current; } // node
	void Accept() { accepted = Options() && active != Conversation::none; }

private:
	enum Result { Running, Done, DoneAtOnce, Ended };

	ConversationHost& host;
	const std::shared_ptr<const Conversation> conversation;
	std::unique_ptr<SequencerScript> script;
	uint32_t current, chosen = Conversation::none; // nodes
	bool entered = false, said = false, ended = false, commentary = false;
	bool choosing = false, accepted = false;
	uint32_t active = Conversation::none;
	std::vector<const Conversation::Exit*> offered;
	float left = 0.f;

	Result Step(const Conversation::Node& node, float seconds);
	bool Fits(const std::vector<Conversation::Query>& queries, bool& known);
	bool Offer(const Conversation::Node& node); // false if a condition is not known
	template<class Match> bool Choose(const Conversation::Node& node, Match match);
};

// Conversations of people in the level, side by side. Instances stand for them, whose ids are used here
class Talks {
public:
	// Nothing happens if this conversation is running. `resumes` begins where it was left, 0x6B9D70
	void Start(uint32_t talk, uint32_t conversation, std::unique_ptr<ConversationHost> host, bool resumes); // 0x6B9BB0
	void Stop(uint32_t talk); // 0x6B93C0. This and Leave take effect with the next update
	void Leave(uint32_t talk); // 0x6B93F0, but its place is remembered
	std::vector<uint32_t> Update(float seconds); // those that are over now
	std::vector<uint32_t> Running() const;
	ConversationRunner *Choosing() const; // that waits for the player, or null
	void Reset();

private:
	struct Talk {
		uint32_t id, conversation;
		std::unique_ptr<ConversationHost> host;
		std::unique_ptr<ConversationRunner> runner; // goes before the host
		bool ended = false;
	};
	std::vector<std::shared_ptr<Talk>> talks;
	std::map<uint32_t, uint32_t> places; // nodes, by conversation

	void End(uint32_t talk, bool remember);
};

// One after the other. Commentary by the developers gives way to the others.
class Briefings {
public:
	explicit Briefings(ConversationHost& host) : host(host) {}

	void Play(uint32_t id); // 0x6BCB00
	void Stop(uint32_t id); // 0x6BC840, also if it is yet to come
	void OfferNext() { offersNext = true; } // 0x6BC5A0. The player decides whether the next one is played
	void Trigger(); // 0x6BD250, by the player: plays what is offered, or stops it
	bool IsPlaying(uint32_t id) const { return runner && current == id; } // 0x6BC540
	bool IsAnyPlaying() const { return runner != nullptr; } // 0x6BC570
	bool WasHeard(uint32_t id) const { return heard.count(id) != 0; } // 0x6BC690
	ConversationRunner *Current() const { return runner.get(); } // null if none is playing
	uint32_t Offered() const { return offered; } // 0 if there is none
	void Update(float seconds);
	void Reset();

private:
	ConversationHost& host;
	std::deque<uint32_t> queue;
	std::set<uint32_t> heard;
	std::shared_ptr<ConversationRunner> runner;
	uint32_t current = 0, offered = 0;
	bool offersNext = false, triggered = false;

	void Finish();
};
