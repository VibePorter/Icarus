#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <set>
#include "Barks.h"
#include "HealthUpdate.h"
#include "cdc/dtp/soundplex.h"
#include "cdc/dtp/unitdata.h"
#include "cdcAnim/AnimComponentV2.h"
#include "cdcAnim/AnimGraphRun.h"
#include "cdcAnim/FaceFx.h"
#include "cdcMath/VectorInlines.h"
#include "cdcResource/CharacterData.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/ResolveSection.h"
#include "cdcSound/SoundPlex.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/StreamUnit.h"
#include "game/SequencerUpdate.h"
#include "game/dtp/objecttypes/globaldatabase.h"
#include "game/dtp/objecttypes/npcintro.h"

// People speak through a sound with them as its speaker, whose stream has the movement of the face.
//
// Not from retail: how close the player has to be and look, where it depends on contextual actions, and
// that this is the event PlayerInteract for the reason of its name. Retail asks its systems for many
// facts. Here nobody draws a weapon, hides from view or faints, and lines that depend on others stay out.

using namespace cdc;

extern GlobalDatabase *globalDatabase;
extern uint32_t subtitleIndex; // see SoundPlexStream.cpp

namespace {

constexpr uint32_t familyNpc = 0x53;
constexpr float talkDistance = 250.f;

Instance *findPerson(int32_t id) {
	for (Instance *instance : InstanceManager::s_instances)
		if (instance->introUniqueID == id && instance->objectFamilyId == familyNpc)
			return instance;
	return nullptr;
}

class SpeechClock : public FaceClock {
	const std::weak_ptr<Speech> speech;
public:
	explicit SpeechClock(std::weak_ptr<Speech> speech) : speech(std::move(speech)) {}
	bool GetTime(float& seconds) override {
		const auto playing = speech.lock();
		return playing && playing->GetTime(seconds);
	}
};

Vector headOf(const Instance& person) {
	const AnimComponentV2 *anim = person.animComponentV2;
	Vector head = person.position;
	head.z += 165.f;
	if (anim && anim->matrices && anim->model && person.object->character && !person.object->character->face.bones.empty()) {
		const uint32_t segment = person.object->character->face.firstSegment;
		if (segment < uint32_t(anim->model->oldNumSegments)) {
			const Matrix& bone = anim->matrices[segment];
			head = {bone.m[3][0], bone.m[3][1], bone.m[3][2], 0.f};
		}
	}
	return head;
}

struct Person : Speaker { // referred to by the sounds that it starts
	int32_t id;
	BarkChooser chooser;
	const BarkTable::Bark *bark = nullptr; // valid while the person exists
	bool tellsEnd = false; // when it was said
	bool line = false, stopped = false; // of a conversation, and before its stream started
	uint32_t text = 0; // that the line shows
	SoundHandle sound; // until its stream starts
	std::weak_ptr<Speech> speech;

	bool IsSpeaking() const {
		if (sound.isSet() && *sound)
			return true;
		const auto playing = speech.lock();
		return playing && playing->IsPlaying();
	}

	void EndLine() {
		if (text && subtitleIndex == text)
			subtitleIndex = 0;
		text = 0;
		line = false;
	}

	void Speaks(std::shared_ptr<Speech> next) override {
		speech = next;
		if (stopped) {
			subtitleIndex = 0;
			return next->Stop();
		}
		if (line)
			text = subtitleIndex; // the sound has just shown it
		Instance *person = findPerson(id);
		if (!person)
			return next->Stop();
		BARK_Speak(person, next);
	}
};

std::unordered_map<int32_t, std::shared_ptr<Person>> people; // those who said something
BarkHistory history;

std::shared_ptr<Person>& stateOf(int32_t id) {
	auto& state = people[id];
	if (!state) {
		state = std::make_shared<Person>();
		state->id = id;
	}
	return state;
}
float now = 0.f;

bool fits(const BarkTable::Condition& condition) {
	const GlobalDatabase& data = *globalDatabase;
	const char *name = data.facts && condition.fact < data.numFacts ? data.facts[condition.fact].name : nullptr;
	if (!name)
		return false;
	const BarkFact& fact = data.facts[condition.fact];
	for (const char *isFalse : {"PlayerWeaponDrawn", "IsCloaked", "IsUnconscious"})
		if (!std::strcmp(name, isFalse))
			return fact.values && condition.value < fact.numValues && !fact.values[condition.value];
	static std::set<uint32_t> known;
	if (known.insert(condition.fact).second)
		fprintf(stderr, "Bark: the fact %s is not implemented, lines that depend on it are left out\n", name);
	return false;
}

uint32_t randomBelow(uint32_t count) {
	return std::min(uint32_t(AnimGraphRun::Random() * count), count - 1);
}

int32_t voiceOf(const Instance& person) { // 0x7864D7
	const auto *intro = static_cast<const dtp::IntroDataNpc*>(person.introData);
	if (!intro || intro->type != dtp::IntroDataNpc::kType)
		return -1;
	const uint16_t voice = intro->voice && !intro->voice->kind ? intro->voice->number : intro->ownVoice;
	return voice == 0xFFFF ? -1 : voice;
}

int32_t cityOf(const Instance& person) {
	const StreamUnit *unit = STREAM_GetStreamUnitWithID(person.m_streamComponent__m_birthStreamUnitID);
	return unit && unit->level && unit->level->unitData ? int8_t(unit->level->unitData->dword11C) : -1;
}

}

bool BARK_Say(Instance *person, uint32_t event) {
	if (!person || !globalDatabase || person->objectFamilyId != familyNpc || !person->object || !person->object->character)
		return false;
	if (const HealthSystem *health = HEALTH_Of(person); health && (health->IsDead() || health->IsUnconscious()))
		return false;
	const int32_t id = person->introUniqueID;
	auto& state = stateOf(id);
	if (state->line)
		return false;
	BarkChooser::Speaker speaker {voiceOf(*person), cityOf(*person), state->IsSpeaking() ? state->bark : nullptr,
		event == globalDatabase->barkPlayerInteract};
	const BarkTable::Bark *bark = nullptr;
	const uint32_t soundId = state->chooser.Choose(person->object->character->barks, event, speaker, history, now, fits, randomBelow, bark);
	auto *plex = soundId ? static_cast<dtp::SoundPlex*>(g_resolveSections[7]->GetBasePointer(soundId)) : nullptr;
	if (!plex)
		return false;
	if (const auto speech = state->speech.lock()) // it was less important
		speech->Stop();
	if (person->animComponentV2)
		person->animComponentV2->StopSpeaking();
	SoundHandle sound = SOUND_StartPaused(plex, 0.f); // TODO: it starts at once
	if (!sound.isSet() || !*sound)
		return false;
	sound->speaker = state;
	state->sound = sound;
	state->bark = bark;
	state->tellsEnd = true;
	state->stopped = false;
	return true;
}

bool BARK_SayLine(Instance *person, uint32_t soundId) { // 0x6C9BA0
	auto *plex = static_cast<dtp::SoundPlex*>(g_resolveSections[7]->GetBasePointer(soundId));
	if (!plex || !person || person->objectFamilyId != familyNpc)
		return false;
	const uint32_t id = uint32_t(person->introUniqueID);
	auto& state = stateOf(person->introUniqueID);
	BARK_StopLine(id);
	if (const auto speech = state->speech.lock()) // a bark
		speech->Stop();
	if (person->animComponentV2)
		person->animComponentV2->StopSpeaking();
	state->speech.reset();
	state->tellsEnd = false;
	state->bark = nullptr;
	SoundHandle sound = SOUND_StartPaused(plex, 0.f); // TODO: it starts at once
	if (!sound.isSet() || !*sound)
		return false;
	state->stopped = false;
	state->line = true;
	state->sound = sound;
	sound->speaker = state;
	return true;
}

bool BARK_IsSayingLine(uint32_t person) {
	const auto it = people.find(int32_t(person));
	return it != people.end() && it->second->line && it->second->IsSpeaking();
}

bool BARK_IsSpeaking(uint32_t person) {
	const auto it = people.find(int32_t(person));
	return it != people.end() && it->second->IsSpeaking();
}

void BARK_StopLine(uint32_t id) {
	const auto it = people.find(int32_t(id));
	if (it == people.end() || !it->second->line)
		return;
	Person& state = *it->second;
	state.stopped = true;
	state.sound = SoundHandle();
	if (const auto speech = state.speech.lock())
		speech->Stop();
	if (Instance *person = findPerson(int32_t(id)); person && person->animComponentV2)
		person->animComponentV2->StopSpeaking();
	state.EndLine();
}

bool BARK_TalkTo(const Instance *player, VectorArg eyes, VectorArg direction) {
	if (!globalDatabase)
		return false;
	const uint32_t ignored[] {player ? uint32_t(player->introUniqueID) : 0};
	CollisionHit hit;
	if (!COLLISION_Line(eyes, eyes + direction * talkDistance, {CollisionQuery::SIGHT, ignored, player ? 1u : 0u}, hit) || !hit.instance)
		return false;
	Instance *person = findPerson(int32_t(hit.instance));
	bool usual = true;
	const bool handled = person && SEQUENCER_Talk(hit.instance, usual); // 0x6BBFA0
	return (usual && BARK_Say(person, globalDatabase->barkPlayerInteract)) || handled;
}

void BARK_Speak(Instance *person, const std::shared_ptr<Speech>& speech, FacePlayer *player) {
	speech->SetPosition(headOf(*person));
	auto face = std::make_shared<FaceAnimation>();
	if (speech->face.empty() || (!person->animComponentV2 && !player))
		return;
	if (!face->Parse(speech->face.data(), speech->face.size())) {
		fprintf(stderr, "Bark: malformed movement of a face\n");
		return;
	}
	auto clock = std::make_shared<SpeechClock>(speech);
	if (person->animComponentV2)
		person->animComponentV2->Speak(std::move(face), std::move(clock));
	else
		player->Start(std::move(face), std::move(clock));
}

void BARK_Follow(const Instance *person, Speech& speech) { speech.SetPosition(headOf(*person)); }

void BARK_Update(float seconds) {
	now += seconds;
	std::vector<std::pair<uint32_t, uint32_t>> ended;
	for (auto it = people.begin(); it != people.end();) {
		Person& state = *it->second;
		const Instance *person = findPerson(state.id);
		const auto speech = state.speech.lock();
		if (!person) {
			if (speech)
				speech->Stop();
			state.EndLine();
			it = people.erase(it);
			continue;
		}
		if (speech && speech->IsPlaying())
			speech->SetPosition(headOf(*person));
		if (state.line && !state.IsSpeaking())
			state.EndLine();
		if (state.tellsEnd && !state.IsSpeaking()) {
			state.tellsEnd = false;
			ended.emplace_back(uint32_t(state.id), state.bark->event);
		}
		++it;
	}
	for (auto& [person, event] : ended)
		SEQUENCER_BarkEnded(person, event);
}
