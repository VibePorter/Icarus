#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include "BriefingUpdate.h"
#include "Conversation.h"
#include "ObjectiveManager.h"
#include "SequencerUpdate.h"
#include "DX3Player.h"
#include "cdc/dtp/soundplex.h"
#include "cdcLocale/localstr.h"
#include "cdcResource/DTPTypes.h"
#include "cdcResource/ResolveSection.h"
#include "cdcResource/SectionRecord.h"
#include "cdcResource/ResolveObject.h"
#include "cdcSound/SoundPlex.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/StreamUnit.h"
#include "game/Actor/Barks.h"
#include "game/Subtitles.h"

// Not from retail: there is no movie that shows who speaks, so all texts are normal subtitles
// and options a plain list, and briefings do not wait for what the player does (0x6BD491).

using namespace cdc;

namespace {

// 0xE10E5C. Lines of these people are commentary
constexpr const char *developers[] {
	"Antoine Thisdale", "Francois McCann", "Hubert Corriveau", "Mary DeMarle", "Steve Szczepkowski", "Steven Ciciola",
	"Jean-Francois Dugas", "Jonathan Jacques-Belletete", "Patrick Garon", "Yannick Tabone", "Louis-\xC3\x89tienne Rivet",
};

struct Voice : Speaker {
	std::weak_ptr<Speech> speech;
	uint32_t text = 0; // 0 for that of the sound
	bool stopped = false; // before the stream started

	void Speaks(std::shared_ptr<Speech> next) override {
		speech = next;
		if (stopped)
			return next->Stop();
		if (text) // over that of the sound
			Subtitles::Get().Show(text, localstr_get(text), 0, next);
	}
};

class Host : public ConversationHost {
	SoundHandle sound; // until its stream starts
	std::shared_ptr<Voice> voice;

public:
	bool commentary = false;

	std::shared_ptr<const Conversation> Find(uint32_t id) override {
		const void *payload = DTPDataSection::getPointer(id);
		if (!payload)
			return nullptr;
		auto conversation = std::make_shared<Conversation>();
#ifdef ICARUS_NATIVE_RESOURCES
		const auto *data = getDtp<Conversation>(id);
		if (data)
			*conversation = *data;
#else
		const bool data = readConversation(SectionRecord(), reinterpret_cast<uintptr_t>(payload), DTPDataSection::getSize(id), *conversation);
#endif
		if (!data)
			fprintf(stderr, "Briefing: %x is malformed and cannot start\n", id);
		return data ? conversation : nullptr;
	}

	bool UsesCommentary() override { return commentary; }

	bool IsDeveloper(uint32_t speaker) override { // 0x7DA7A0
		const void *profile = DTPDataSection::getPointer(speaker);
		uint16_t name;
		if (!profile || DTPDataSection::getSize(speaker) < 2)
			return false;
		memcpy(&name, profile, 2);
		const char *text = localstr_get(name);
		return text && std::any_of(std::begin(developers), std::end(developers), [&](const char *known) { return !strcmp(known, text); });
	}

	void Say(const Conversation::Line& line) override { // 0x6C7880
		StopSpeaking();
		if (const char *trace = std::getenv("ICARUS_BRIEFING_TRACE"); trace && *trace == '1')
			fprintf(stderr, "Briefing: line with sound %x and text %u\n", line.sound, line.text);
		if (!line.sound) // it is only a pause, without its text
			return;
		voice = std::make_shared<Voice>();
		voice->text = line.text == 0xFFFF ? 0 : line.text;
		auto *plex = static_cast<dtp::SoundPlex*>(g_resolveSections[7]->GetBasePointer(line.sound));
		if (!plex)
			return;
		sound = SOUND_StartPaused(plex, 0.f); // TODO: it starts at once
		if (sound.isSet() && *sound)
			sound->speaker = voice;
	}

	bool IsSpeaking() override {
		if (sound.isSet() && *sound)
			return true;
		const auto speech = voice ? voice->speech.lock() : nullptr;
		if (speech && speech->IsPlaying())
			return true;
		StopSpeaking();
		return false;
	}

	void StopSpeaking() override {
		sound = SoundHandle();
		if (!voice)
			return;
		voice->stopped = true;
		if (const auto speech = voice->speech.lock())
			speech->Stop();
		voice = nullptr;
	}

	uint32_t Random(uint32_t count) override {
		return std::min(uint32_t(SEQUENCER_Host().Random(0.f, float(count))), count - 1);
	}

	int32_t ObjectiveState(uint32_t id) override {
		DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
		return player && player->objectiveManager ? int32_t(player->objectiveManager->getObjectiveState(id)) : 0;
	}

	bool GetBool(uint32_t variable) override { return SEQUENCER_Host().GetBool(variable); }
	int32_t GetInt(uint32_t variable) override { return SEQUENCER_Host().GetInt(variable); }
	std::unique_ptr<SequencerScript> CreateScript(uint32_t type) override { return SEQUENCER_Host().CreateScript(type); }
	uint32_t Call(SequencerScript& script, uint16_t function) override { return SEQUENCER_Host().Call(script, function, {}); }

	void Act(const Conversation::Action& action) override {
		using Action = Conversation::Action;
		const uint32_t id = action.args[0], operation = action.args[1];
		switch (action.kind) {
		case Action::Graph: // 0x6BAB40
			if (operation == 0)
				SEQUENCER_Start(id);
			else if (operation == 1)
				SEQUENCER_Stop(id);
			else if (operation == 2)
				SEQUENCER_SendSymbol(id, uint16_t(action.args[2]));
			return;
		case Action::SetVariable: { // 0x6BAB90
			SequencerGraph::Action same;
			same.kind = SequencerGraph::Action::SetVariable;
			std::copy(std::begin(action.args), std::end(action.args), same.args);
			return SEQUENCER_Host().SetVariable(same);
		}
		case Action::Briefing: // 0x6BAF10
			if (operation == 0)
				BRIEFING_Play(id);
			else if (operation == 1)
				BRIEFING_Stop(id);
			else if (operation == 2)
				BRIEFING_OfferNext();
			return;
		}
		Missing(action.kind == 6 ? "the objective on the screen" : action.kind == 7 ? "loading other units" : "an action of another kind");
	}

	void Missing(const char *what) override {
		static std::set<std::string> known;
		if (known.insert(what).second)
			fprintf(stderr, "Briefing: %s is not implemented or not there, also in others\n", what);
	}
};

Host host;
Briefings briefings(host);

// Not from retail: the player can walk away and do anything meanwhile, and a line is heard from nowhere
// if the data does not say who speaks, or if it is no person.
class TalkHost final : public Host {
	const std::vector<TalkData::Person> people;
	uint32_t speaker = 0; // instance, 0 if it comes from nowhere

public:
	explicit TalkHost(std::vector<TalkData::Person> people) : people(std::move(people)) {}

	void Say(const Conversation::Line& line) override {
		StopSpeaking();
		if (!line.byPlayer)
			for (auto& person : people)
				if (person.role == line.role) {
					Instance *instance = Instance::Find(person.instance);
					if (!instance)
						return;
					if (!BARK_SayLine(instance, line.sound))
						break;
					if (line.waits) // otherwise the next line does not stop it
						speaker = person.instance;
					return;
				}
		Host::Say(line);
	}
	bool IsSpeaking() override { return speaker ? BARK_IsSayingLine(speaker) : Host::IsSpeaking(); }
	void StopSpeaking() override {
		if (speaker)
			BARK_StopLine(speaker);
		speaker = 0;
		Host::StopSpeaking();
	}
};

Talks talks;

ConversationRunner *choosing() {
	if (auto *runner = briefings.Current(); runner && runner->Options())
		return runner;
	return talks.Choosing();
}

}

void BRIEFING_Play(uint32_t id) { briefings.Play(id); }
void BRIEFING_Stop(uint32_t id) { briefings.Stop(id); }
void BRIEFING_OfferNext() { briefings.OfferNext(); }
bool BRIEFING_IsPlaying(uint32_t id) { return briefings.IsPlaying(id); }
bool BRIEFING_IsAnyPlaying() { return briefings.IsAnyPlaying(); }
bool BRIEFING_WasHeard(uint32_t id) { return briefings.WasHeard(id); }
void BRIEFING_UseCommentary(bool use) { host.commentary = use; }
void BRIEFING_Trigger() { briefings.Trigger(); }

// The id of the conversation that the instance stands for. 0 or ~0 if it does not say
static uint32_t talkOf(const Instance& talk, TalkData& data) {
	bool read = false;
	for (const StreamUnit& unit : StreamTracker)
		if (!read && talk.introData && unit.used && unit.resolveObject && unit.resolveObject->m_pRecord)
			read = readTalk(*unit.resolveObject->m_pRecord, reinterpret_cast<uintptr_t>(talk.introData), data);
	return read ? DTPDataSection::getId(data.conversation) : ~0u;
}

uint16_t TALK_Symbol(uint32_t talk) { // 0x7CC6F0
	const Instance *instance = Instance::Find(talk);
	TalkData data;
	const uint32_t id = instance ? talkOf(*instance, data) : 0;
	const auto conversation = id && id != ~0u ? host.Find(id) : nullptr;
	return conversation ? conversation->symbol : 0;
}

void TALK_Start(const Instance& talk, bool resumes) {
	TalkData data;
	const uint32_t id = uint32_t(talk.introUniqueID), conversation = talkOf(talk, data);
	if (!conversation || conversation == ~0u) {
		fprintf(stderr, "Conversation: instance %u does not say which one it stands for\n", id);
		return;
	}
	for (auto& person : data.people)
		if (!Instance::Find(person.instance)) {
			fprintf(stderr, "Conversation: %x cannot start, instance %u is not there\n", conversation, person.instance);
			return;
		}
	talks.Start(id, conversation, std::make_unique<TalkHost>(data.people), resumes);
}
void TALK_Start(uint32_t talk) {
	if (const Instance *instance = Instance::Find(talk))
		TALK_Start(*instance, false);
}
void TALK_Stop(uint32_t talk) { talks.Stop(talk); }
void TALK_Leave(uint32_t talk) { talks.Leave(talk); }

bool BRIEFING_GetOptions(BriefingOption (&options)[4]) { // 0x6C8960
	for (auto& option : options)
		option = {};
	const auto *runner = choosing();
	if (!runner)
		return false;
	for (auto *exit : *runner->Options()) {
		auto& from = exit->option;
		auto& option = options[from.place];
		if (option.exists) // the first one is taken
			continue;
		const char *label = from.label ? localstr_get(from.label) : nullptr, *text = from.text ? localstr_get(from.text) : nullptr;
		option.exists = true;
		option.active = runner->ActiveOption() == from.place;
		option.label = label && *label ? label : from.name.c_str(); // not from retail, which leaves it empty
		option.text = text && *text ? text : option.label;
	}
	return true;
}
void BRIEFING_ActivateOption(uint32_t place) {
	if (auto *runner = choosing())
		runner->Activate(place);
}
void BRIEFING_AcceptOption() {
	if (auto *runner = choosing())
		runner->Accept();
}
void BRIEFING_Update(float seconds) {
	briefings.Update(seconds);
	for (const uint32_t talk : talks.Running())
		if (!Instance::Find(talk)) // its level is gone
			talks.Stop(talk);
	for (const uint32_t talk : talks.Update(seconds))
		SEQUENCER_TalkEnded(talk);
}
void BRIEFING_Destroy() {
	briefings.Reset();
	talks.Reset();
}
