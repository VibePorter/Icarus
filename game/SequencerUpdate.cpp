#include <algorithm>
#include <bit>
#include <cstdio>
#include <set>
#include <unordered_map>
#include "BriefingUpdate.h"
#include "Cinematic.h"
#include "CinematicUpdate.h"
#include "GameState.h"
#include "Sequencer.h"
#include "SequencerUpdate.h"
#include "cdc/dtp/unitdata.h"
#include "cdcAnim/AnimGraphRun.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcSound/AudioMix.h"
#include "cdcObjects/UberObject.h"
#include "cdcResource/DTPTypes.h"
#include "cdcResource/ScriptSection.h"
#include "cdcResource/SectionRecord.h"
#include "cdcScript/GCObject.h"
#include "cdcScript/ScriptManager.h"
#include "cdcScript/ScriptObject.h"
#include "cdcScript/ScriptType.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Intro.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/StreamUnit.h"
#include "game/Actor/Barks.h"
#include "game/Actor/MovementUpdate.h"
#include "game/DX3Player.h"
#include "game/script/game/GameValues.h"
#include "game/script/game/NtSmartScript.h"
#include "game/video/VideoPlayer.h"

using namespace cdc;

namespace {

class Script final : public SequencerScript {
public:
	GCPtr<ScriptObject> object;
	~Script() override { object->Stop(); } // it lives until the next collection
};

const char *missingAction(uint32_t kind) {
	switch (kind) {
	case 4: return "an animation of somebody";
	case 5: case 11: return "a message on the screen";
	case 6: return "the objective on the screen";
	case 7: return "loading other units";
	case 8: case 9: return "what somebody does";
	case 16: return "a change of an instance";
	}
	return "unknown";
}

void report(const char *what, uint32_t kind) {
	static std::set<uint32_t> known;
	if (known.insert(kind).second)
		fprintf(stderr, "Sequencer: %s (action %u) is not implemented and skipped, also in other graphs\n", what, kind);
}

class Host final : public SequencerHost {
	struct Loaded {
		const void *payload;
		std::shared_ptr<const Graph> graph; // null if it is malformed
	};
	std::unordered_map<uint32_t, Loaded> graphs;

public:
	struct Video { uint32_t id; int updates; };
	std::vector<Video> videos;
	void Clear() {
		graphs.clear();
		videos.clear();
	}

	std::shared_ptr<const Graph> Find(uint32_t id) override {
		const void *payload = DTPDataSection::getPointer(id);
		if (!payload) {
			graphs.erase(id);
			return nullptr;
		}
		Loaded& loaded = graphs[id];
		if (loaded.payload == payload)
			return loaded.graph;
		loaded = {payload, nullptr};
#ifdef ICARUS_NATIVE_RESOURCES
		if (const auto *graph = getDtp<Graph>(id))
			loaded.graph = std::make_shared<Graph>(*graph);
#else
		auto graph = std::make_shared<Graph>();
		if (readSequencer(SectionRecord(), reinterpret_cast<uintptr_t>(payload), DTPDataSection::getSize(id), *graph))
			loaded.graph = graph;
#endif
		if (!loaded.graph)
			fprintf(stderr, "Sequencer: graph %x is malformed and cannot start\n", id);
		return loaded.graph;
	}

	bool GetBool(uint32_t variable) override { return GetGameBool(variable); }
	int32_t GetInt(uint32_t variable) override { return GetGameInt(variable); }

	void SetVariable(const Graph::Action& action) override { // 0x6BAB90
		const uint32_t id = action.args[0], value = action.args[2];
		switch (action.args[1]) {
		case 0: return SetGameBool(id, uint8_t(value) != 0);
		case 1: return SetGameInt(id, int32_t(value));
		case 3: return SetGameBool(id, !GetGameBool(id));
		case 4: return SetGameInt(id, int32_t(uint32_t(GetGameInt(id)) + value));
		}
		report("a change of a variable that is a float", action.kind);
	}

	float Random(float min, float max) override { return min + (max - min) * AnimGraphRun::Random(); }
	bool InstanceExists(uint32_t id) override { return Instance::Find(id); }
	bool AllLoaded() override { return !STREAM_IsLoading(); }

	bool CinematicLoaded(const Graph::Cinematic& c) override { return g_cinematics->IsLoaded({c.index, uint16_t(c.unit)}); }

	uint32_t SpawnPoint() override {
		DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
		return player && player->instance ? uint32_t(player->instance->introUniqueID) : 0;
	}

	std::unique_ptr<SequencerScript> CreateScript(uint32_t id) override {
		auto *scripts = static_cast<ScriptSection*>(g_resolveSections[8]);
		ScriptType *type = scripts->FindScript(id);
		if (!type || !type->blob) {
			fprintf(stderr, "Sequencer: script %x of a graph is not loaded\n", id);
			return nullptr;
		}
		auto script = std::make_unique<Script>();
		script->object = new NsGameObject(type);
		script->object->Start();
		return script;
	}

	uint32_t Call(SequencerScript& script, uint16_t name, const std::vector<Graph::Argument>& values) override { // 0x6BADA0
		GCPtr<ScriptObject> object = static_cast<Script&>(script).object;
		Prototype *prototype = nullptr;
		for (ScriptType *type = object->GetType(); type && !prototype; type = type->getParentType())
			if (auto& functions = type->blob->m_functions)
				for (auto& function : functions)
					if (function.prototype && function.prototype->id8 == name) {
						prototype = function.prototype;
						break;
					}
		Function *function = prototype ? object->GetFunction(object->GetState(), prototype->vtIndex) : nullptr;
		if (!function || function->prototype->GetNumArgs() != values.size()) {
			fprintf(stderr, "Sequencer: function %x of a graph's script is not there\n", name);
			return 0;
		}
		std::vector<DataValue> args(values.size() + 1);
		for (size_t i = 0; i < values.size(); i++) {
			using Argument = Graph::Argument;
			const bool isVariable = values[i].isVariable;
			const uint32_t kind = values[i].kind, variable = values[i].variable;
			uint32_t value = values[i].value;
			args[i] = {};
			if (isVariable && kind == Argument::Bool)
				value = GetGameBool(variable);
			else if (isVariable && kind != Argument::Float)
				value = uint32_t(GetGameInt(variable));
			else if (isVariable)
				report("a function with a variable that is a float", 15);
			if (kind == 8) { // an instance
				Instance *instance = Instance::Find(value);
				args[i].object = instance ? instance->m_scriptObject.Get() : nullptr;
			} else if (kind == Argument::Byte || kind == Argument::Bool) {
				args[i].int8Value = uint8_t(value);
			} else if (kind == Argument::Half) {
				args[i].int16Value = uint16_t(value);
			} else {
				args[i].int32Value = value;
			}
		}
		uint64_t result[16] {};
		object->CallFunction(function, int32_t(values.size()), args.data(), result);
		return uint32_t(result[0]);
	}

	void Act(const Graph& graph, const Graph::Action& action) override {
		using Action = Graph::Action;
		const auto instance = [&] {
			return action.args[0] < graph.instances.size() ? Instance::Find(graph.instances[action.args[0]]) : nullptr;
		};
		switch (action.kind) {
		case Action::Line: // 0x6D9E50
			if (Instance *talk = instance(); talk && (action.args[1] == 0 || action.args[1] == 3))
				TALK_Start(*talk, action.args[1] == 3);
			else if (talk && action.args[1] == 1)
				TALK_Stop(uint32_t(talk->introUniqueID));
			else if (talk && action.args[1] == 2)
				TALK_Leave(uint32_t(talk->introUniqueID));
			return;
		case Action::Bark: // 0x6DA110
			BARK_Say(instance(), action.args[1]);
			return;
		case Action::Command: { // 0x6DA190
			auto& command = graph.commands[action.args[0]];
			Instance *target = Instance::Find(command.instance);
			if (auto *composite = target ? UberObjectComposite::Get(target) : nullptr)
				composite->GetState()->Event(command.number);
			return;
		}
		case Action::Briefing: // 0x6BAF10
			if (action.args[1] == 0)
				BRIEFING_Play(action.args[0]);
			else if (action.args[1] == 1)
				BRIEFING_Stop(action.args[0]);
			else if (action.args[1] == 2)
				BRIEFING_OfferNext();
			return;
		case Action::Video: // 0x6BB110
			if (!icarus::video::play(action.args[0])) {
				fprintf(stderr, "Sequencer: video %x cannot be shown (%s); continuing without it\n",
					action.args[0], icarus::video::failureReason().c_str());
				videos.push_back({action.args[0], 0});
			}
			return;
		case Action::Cinematic: { // 0x6DA270
			auto& cinematic = graph.cinematics[action.args[0]];
			const CinematicId id {cinematic.index, uint16_t(cinematic.unit)};
			switch (action.args[1]) {
			case 0: g_cinematics->Start(id); return;
			case 1: return g_cinematics->Stop(id);
			case 2: return g_cinematics->Keep(id);
			case 6: return; // about what it shows
			case 3: return g_cinematics->Skip(id);
			case 4: g_cinematics->Load(id); return;
			case 5: // 0x6DA37F
				if (action.args[2] < graph.instances.size())
					g_cinematics->Release(id, graph.instances[action.args[2]]);
				return;
			}
			return report("a command for a cinematic", action.kind | action.args[1] << 8);
		}
		case Action::Instance:
			if (action.args[1] == 0)
				return SetInstanceVisible(instance(), uint8_t(action.args[2]) != 0);
			if (action.args[1] == 2)
				return RemoveInstance(instance());
			if (action.args[1] == 1) {
				const uint32_t id = action.args[0] < graph.instances.size() ? graph.instances[action.args[0]] : 0;
				int32_t unit;
				dtp::Intro *intro = id && !Instance::Find(id) ? IntroManager::FindIntroUniqueID(id, &unit) : nullptr;
				if (intro)
					Instance::IntroduceInstance(intro, int16_t(unit), /*force=*/ true);
				else if (!instance())
					report("adding an instance of a level that is not loaded", action.kind | action.args[1] << 8);
				return;
			}
			return report("a change of a person", action.kind | action.args[1] << 8);
		case Action::Person: // 0x6DA860
			if (action.args[1] == 1) // TODO: with what is attached to them, and for good. 0x780430
				return RemoveInstance(instance());
			if (action.args[1] == 0) { // 0x78D270
				DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
				Instance *target = action.args[2] == Action::ThePlayer ? (player ? player->instance : nullptr) :
					action.args[2] < graph.instances.size() ? Instance::Find(graph.instances[action.args[2]]) : nullptr;
				if (instance() && target)
					MOVEMENT_TurnTo(instance(), target->position);
				return;
			}
			return report(action.args[1] == 3 ? "the way of a person" :
				"what the health of a person is told", action.kind | action.args[1] << 8);
		case Action::Player: // 0x6DA9F0
			switch (action.args[0]) {
			case Action::MoveTo:
				if (action.args[1] < graph.instances.size())
					GAME_MovePlayer(graph.instances[action.args[1]]);
				return;
			case Action::Input: return GAME_LockPlayer(!uint8_t(action.args[1]));
			case Action::Visible: return; // the player is never drawn
			case Action::Protect: // 0x6DAA6A
				if (DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr)
					player->health.invulnerable = uint8_t(action.args[1]) != 0;
				return;
			}
			return report(action.args[0] == Action::ResetEffects ? "ending the effects on the player" :
				action.args[0] == Action::ResetActions ? "ending what the player does" : "a command for the player",
				action.kind | action.args[0] << 8);
		case Action::Screen: // 0x6DA3F0
			switch (action.args[0]) {
			case Action::Hud: return uint8_t(action.args[1]) ? GAME_ShowHud() : GAME_HideHud();
			case Action::Fade: return GAME_Fade(uint8_t(action.args[1]) != 0, std::bit_cast<float>(action.args[2]));
			case Action::Mute: return SetAudioMuted(uint8_t(action.args[1]) != 0);
			}
			return report(action.args[0] == Action::Dismiss ? "closing what the player has open" : "a message on the screen",
				action.kind | action.args[0] << 8);
		}
		report(missingAction(action.kind), action.kind);
	}
};

Host host;
Sequencer sequencer(host);

}

void SEQUENCER_Start(uint32_t id) { sequencer.Start(id); }
void SEQUENCER_Stop(uint32_t id) { sequencer.Stop(id); }
void SEQUENCER_Pause(uint32_t id, bool paused) { sequencer.Pause(id, paused); }
void SEQUENCER_SendSymbol(uint32_t id, uint16_t symbol) { sequencer.SendSymbol(id, symbol); }
bool SEQUENCER_IsPlaying(uint32_t id) { return sequencer.IsPlaying(id); }

template<class Do> static void eachOfUnit(const StreamUnit& unit, Do act) {
	const auto *data = unit.level ? unit.level->unitData : nullptr;
	const auto *post = data ? data->postprocessing : nullptr;
	for (uint32_t i = 0; post && post->sequencers && i < post->numSequencers; i++)
		act(post->sequencers[i]);
}

void SEQUENCER_UnitLoaded(const StreamUnit& unit) {
	eachOfUnit(unit, [](const dtp::UnitData::Sequencer& entry) {
		if (!entry.variable || GetGameBool(entry.variable) == (entry.wanted != 0))
			sequencer.Start(entry.graph);
	});
}

void SEQUENCER_LevelEntered(const StreamUnit& unit) { sequencer.Unit(uint32_t(unit.StreamUnitID), SequencerGraph::Loaded); }

void SEQUENCER_UnitDumped(const StreamUnit& unit) {
	sequencer.Unit(uint32_t(unit.StreamUnitID), SequencerGraph::Unloaded);
	eachOfUnit(unit, [](const dtp::UnitData::Sequencer& entry) { sequencer.Stop(entry.graph); });
}

void SEQUENCER_Reaction(uint32_t instance, uint32_t reaction) { sequencer.Reaction(instance, reaction); }
bool SEQUENCER_Talk(uint32_t person, bool& usual) { return sequencer.Talk(person, usual); }
void SEQUENCER_BarkEnded(uint32_t person, uint32_t event) { sequencer.BarkEnded(person, event); }
void SEQUENCER_TalkEnded(uint32_t talk) { sequencer.TalkEnded(talk); }
void SEQUENCER_Cinematic(uint32_t index, uint32_t unit, uint32_t event, uint32_t frame) { sequencer.Cinematic(index, unit, event, frame); }
bool SEQUENCER_CanSkip(uint32_t index, uint32_t unit) { return sequencer.CanSkip(index, unit); }

bool SEQUENCER_CanSave() {
	return host.videos.empty() && !sequencer.Waits([](const SequencerGraph& graph, const SequencerGraph::Condition& c) {
		return c.kind == SequencerGraph::Condition::BarkEnded && c.args[0] < graph.instances.size() && BARK_IsSpeaking(graph.instances[c.args[0]]);
	});
}

Sequencer::Saved SEQUENCER_Save() { return sequencer.Save(); }
void SEQUENCER_Restore(const Sequencer::Saved& saved) { sequencer.Restore(saved); }

void SEQUENCER_Update(float seconds) {
	icarus::video::update(seconds);
	icarus::video::Event event;
	if (icarus::video::popEvent(event)) // one per update, so that graphs reach the step that waits for the next
		sequencer.Video(event.id, event.kind);
	// Unavailable playback retains the old explicit fallback so smoke runs and
	// unsupported platforms can still advance through a video action.
	for (auto& video : host.videos)
		if (++video.updates == 1)
			sequencer.Video(video.id, SequencerGraph::VideoStarted);
		else if (video.updates == 3)
			sequencer.Video(video.id, SequencerGraph::VideoEnded);
	std::erase_if(host.videos, [](auto& video) { return video.updates >= 3; });
	CINEMATIC_Update(seconds);
	sequencer.Update(seconds);
	BRIEFING_Update(seconds);
}

SequencerHost& SEQUENCER_Host() { return host; }

void SEQUENCER_Destroy() {
	GAME_Reset();
	BRIEFING_Destroy();
	CINEMATIC_Destroy();
	sequencer.Reset();
	host.Clear();
}
