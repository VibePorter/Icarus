#include <cmath>
#include <cstdio>
#include <cstring>
#include "NativeMethods.h"
#include "cdc/dtp/unitdata.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/StreamUnit.h"
#include "NsScenario.h"
#include "NtSmartScript.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcResource/DTPTypes.h"
#include "cdcScript/NativeInit.h"
#include "cdcScript/ScriptExec.h"
#include "cdcScript/ScriptStorage.h"
#include "cdcScript/Skipped.h"
#include "cdcSound/SoundGroups.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/stream.h"
#include "game/BriefingUpdate.h"
#include "game/DX3Player.h"
#include "game/GameState.h"
#include "game/LightAnimation.h"
#include "game/ObjectiveManager.h"
#include "game/SequencerUpdate.h"
#include "game/dtp/objective.h"

using namespace cdc;

static DX3Player *currentPlayer() {
	return PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
}

static void returnBool(void *result, bool value) { *static_cast<uint8_t*>(result) = value; }

static void playerGet(void*, int32_t, DataValue*, void *result) {
	DX3Player *player = currentPlayer();
	Instance *instance = player ? player->instance : nullptr;
	GCAssign<GCObject>(*static_cast<GCObject**>(result), instance ? instance->m_scriptObject.Get() : nullptr);
}

static void playerIndex(void*, int32_t, DataValue*, void *result) { // always 1 in retail
	const int32_t index = 1;
	memcpy(result, &index, 4);
}

static void playerExists(void*, int32_t, DataValue*, void *result) {
	DX3Player *player = currentPlayer();
	returnBool(result, player && player->instance);
}

// Lets the script wait until there is a player in the level. 0x4DF060
class WaitForPlayer final : public NativeSequence {
	bool IsActive() override {
		DX3Player *player = currentPlayer();
		return !player || !player->instance;
	}
};

static void playerWait(void*, int32_t, DataValue*, void *result) {
	static_cast<std::unique_ptr<NativeSequence>*>(result)->reset(new WaitForPlayer);
}

// Objectives and missions. The second word of the value is the id of their data. Retail keeps a
// pointer in the first one, here they are looked up each time. If the data is not loaded nothing
// is created: it counts as not assigned and cannot change.

static uint32_t idOf(const void *value) {
	uint32_t id;
	memcpy(&id, static_cast<const uint8_t*>(value) + 4 * slotScale, 4);
	return id;
}

static Objective *find(const void *value, Objective*) {
	DX3Player *player = currentPlayer();
	return player && player->objectiveManager ? player->objectiveManager->getOrCreateObjective(idOf(value)) : nullptr;
}

static Mission *find(const void *value, Mission*) {
	DX3Player *player = currentPlayer();
	return player && player->objectiveManager && getDtp<dtp::Mission>(idOf(value)) ?
		player->objectiveManager->getMission(idOf(value)) : nullptr;
}

template<class T, ObjectiveState state> void isInState(void *value, int32_t, DataValue*, void *result) {
	const T *found = find(value, static_cast<T*>(nullptr));
	returnBool(result, found ? found->isInState(state) : state == ObjectiveState::kNotAssigned);
}

template<class T, ObjectiveState state, bool force> void changeState(void *value, int32_t, DataValue*, void*) {
	if (T *found = find(value, static_cast<T*>(nullptr)))
		found->stateTransition(state, force);
	else
		fprintf(stderr, "Script: objective or mission %x is not loaded, its state does not change\n", idOf(value));
}

// The locators that show the way to an objective. They are hidden or shown, but there is no HUD yet.

template<bool active> static void setLocator(void *value, int32_t, DataValue*, void*) { // 0x7CEF00, 0x7CEF50
	uint32_t words[4]; // cached objective in retail, group, index, id of the objective
	for (uint32_t i = 0; i < 4; i++)
		memcpy(&words[i], static_cast<const uint8_t*>(value) + i * 4 * slotScale, 4);
	if (!words[3])
		return;
	DX3Player *player = currentPlayer();
	Objective *objective = player && player->objectiveManager ? player->objectiveManager->getOrCreateObjective(words[3]) : nullptr;
	if (!objective || !objective->updateForScriptableLocator(words[1], words[2], active))
		fprintf(stderr, "Script: locator %u of group %u of objective %x is not loaded\n", words[2], words[1], words[3]);
}

// Upgrades of the player's augmentations. Retail keeps the id of the augmentation instead of its index.

template<bool (PlayerAugmentations::*test)(uint32_t, uint32_t) const>
static void testUpgrade(void *value, int32_t, DataValue*, void *result) { // 0x7CBFD0, 0x7CC020
	uint32_t words[2];
	for (uint32_t i = 0; i < 2; i++)
		memcpy(&words[i], static_cast<const uint8_t*>(value) + i * 4 * slotScale, 4);
	DX3Player *player = currentPlayer();
	returnBool(result, player && (player->augmentations.*test)(words[0], words[1]));
}

static void installUpgrade(void *value, int32_t, DataValue*, void*) { // 0x7CC0C0
	uint32_t words[2];
	for (uint32_t i = 0; i < 2; i++)
		memcpy(&words[i], static_cast<const uint8_t*>(value) + i * 4 * slotScale, 4);
	if (DX3Player *player = currentPlayer())
		player->augmentations.Install(words[0], words[1]);
}

// Briefings, conversations over the radio. The second word is the id of their data

template<void (*function)(uint32_t)> void onBriefing(void *value, int32_t, DataValue*, void*) {
	if (idOf(value) != UINT32_MAX)
		function(idOf(value));
}

template<bool (*test)(uint32_t)> void testBriefing(void *value, int32_t, DataValue*, void *result) { returnBool(result, test(idOf(value))); }

static void offerNextBriefing(void*, int32_t, DataValue*, void*) { BRIEFING_OfferNext(); } // 0x7CC3F0
static void isAnyBriefingPlaying(void*, int32_t, DataValue*, void *result) { returnBool(result, BRIEFING_IsAnyPlaying()); } // 0x7CC470

static void globalsGet(void*, int32_t, DataValue*, void *result) {
	GCAssign<GCObject>(*static_cast<GCObject**>(result), GAME_GetGlobals()); // 0x4D4FB0
}

// Adds the instance if it is not there. Here all are added with their level. 0x4D8FA0
static void instanceSpawn(void *value, int32_t, DataValue*, void*) {
	uint32_t id;
	memcpy(&id, value, 4);
	if (!Instance::Find(id))
		reportSkipped<"adding an instance that did not come with its level">();
}

// Sequencer graphs. The second word is the id of their data

static void sequencerEquals(void *value, int32_t, DataValue *args, void *result) { // 0x7D0100
	if (args[0].nativeValue)
		returnBool(result, idOf(value) == idOf(args[0].nativeValue));
}

// Conversations of people. The first word is the address of the record. 0x7CC610
static void startConversation(void *value, int32_t, DataValue*, void*) {
	const NativeConversationInit *init;
	memcpy(&init, value, sizeof(init));
	if (!init || !init->target) // retail expects one
		return;
	if (init->kind == NativeConversationInit::INSTANCE)
		TALK_Start(*init->target);
	else
		skipped<"a conversation that a person offers">(value, 0, nullptr, nullptr);
}

// Whom a line belongs to, nobody if it is a whole conversation. 0x7CC5C0
static void conversationPerson(void *value, int32_t, DataValue*, void *result) {
	const NativeConversationInit *init;
	memcpy(&init, value, sizeof(init));
	const uint32_t person = init && init->target && init->kind == NativeConversationInit::LINE ? *init->target : 0;
	memcpy(result, &person, 4);
}

static void doNothing(void*, int32_t, DataValue*, void*) {}

static void conversationSymbol(void *value, int32_t, DataValue*, void *result) { // 0x7CC6F0
	const NativeConversationInit *init;
	memcpy(&init, value, sizeof(init));
	uint16_t symbol = 0;
	if (init && init->target) {
		if (init->kind == NativeConversationInit::INSTANCE)
			symbol = TALK_Symbol(*init->target);
		else
			reportSkipped<"the name of a conversation that a person offers">();
	}
	memcpy(result, &symbol, 2);
}

template<void (*function)(uint32_t)> void onSequencer(void *value, int32_t, DataValue*, void*) { function(idOf(value)); }

template<bool paused> void pauseSequencer(void *value, int32_t, DataValue*, void*) { SEQUENCER_Pause(idOf(value), paused); }

static void sequencerSend(void *value, int32_t, DataValue *args, void*) {
	uint16_t symbol;
	if (!args[0].nativeValue)
		return;
	memcpy(&symbol, args[0].nativeValue, 2);
	SEQUENCER_SendSymbol(idOf(value), symbol);
}

static void sequencerIsPlaying(void *value, int32_t, DataValue*, void *result) {
	returnBool(result, SEQUENCER_IsPlaying(idOf(value)));
}

// Scripts give the time in seconds or in frames, of which a second has 30
static void isNotFading(void*, int32_t, DataValue*, void *result) { *static_cast<uint8_t*>(result) = !GAME_IsFading(); }
template<bool black> static void fadeSeconds(void*, int32_t, DataValue *args, void*) { GAME_Fade(black, args[0].floatValue); }
template<bool black> static void fadeFrames(void*, int32_t, DataValue *args, void*) { GAME_Fade(black, args[0].intValue / 30.f); }
static void fadeSlot(void*, int32_t, DataValue *args, void*) {
	if (args[0].intValue != 10) // the others have other colours
		return reportSkipped<"an effect on the whole picture">();
	const float frames = float(args[1].intValue);
	GAME_Fade(frames <= 0.f, std::abs(frames) / 30.f);
}

static uint32_t firstWord(const DataValue& value) {
	uint32_t word = 0;
	if (value.nativeValue)
		memcpy(&word, value.nativeValue, 4);
	return word;
}

// The HUD keeps the reason that a script gives, but only for debugging. Units and instances come as references
static void hudShow(void*, int32_t, DataValue*, void*) { GAME_ShowHud(); } // 0x78A6C0
static void hudHide(void*, int32_t, DataValue*, void*) { GAME_HideHud(); } // 0x78A710

static void changeLevel(const DataValue& unit, uint32_t spawnPoint, const DataValue *chapter) {
	if (chapter && int32_t(firstWord(*chapter)) > 0)
		reportSkipped<"the chapter that a change of the level starts">();
	GAME_ChangeLevel({uint16_t(firstWord(unit)), spawnPoint});
}

// The bool is for a clean start: retail drops the saved state of instances. There is none here, apart
// from sticky values, which stay. TODO
static void levelStart(void*, int32_t, DataValue *args, void*) { changeLevel(args[0], 0, &args[2]); } // 0x78A9D0
static void levelEnter(void*, int32_t, DataValue *args, void*) { changeLevel(args[0], firstWord(args[1]), &args[3]); } // 0x78A9F0
static void levelGoTo(void*, int32_t, DataValue *args, void*) { changeLevel(args[0], firstWord(args[1]), nullptr); } // 0x78AA20

static void isLoading(void*, int32_t, DataValue*, void *result) { returnBool(result, STREAM_IsLoading()); }

static const NativeAction *dataOfAction(const void *action) {
	const NativeActionInit *init;
	memcpy(&init, action, sizeof(init));
	const NativeAction *data = init ? init->actionDtp : nullptr;
#ifdef ICARUS_NATIVE_RESOURCES
	if (init && !data && init->id)
		data = getDtp<NativeAction>(init->id);
#endif
	return data;
}

// Of two actions of scripts. 0x7C90E0 compares their ids, which are not always kept here. Names are unique as well
static void actionEquals(void *value, int32_t, DataValue *args, void *result) {
	const auto nameOf = [](const void *action) { const NativeAction *data = dataOfAction(action); return data ? data->name : nullptr; };
	if (!args[0].nativeValue)
		return;
	const char *a = nameOf(value), *b = nameOf(args[0].nativeValue);
	returnBool(result, a && b ? !strcmp(a, b) : !memcmp(value, args[0].nativeValue, sizeof(void*))); // else the same record, or none
}

static void isActionOfKind(void *value, int32_t, DataValue *args, void *result) { // 0x7C9110
	const NativeAction *action = dataOfAction(value);
	bool is = action && action->kind == args[0].int32Value;
	for (uint32_t i = 0; action && !is && i < action->numKinds; i++)
		is = action->kinds[i] == args[0].int32Value;
	returnBool(result, is);
}

// Two numbers of a level, of its picture as far as their neighbours tell. 0x4E0C40, 0x4E0C80
template<bool second> static void levelNumber(void *value, int32_t, DataValue*, void *result) {
	uint32_t id;
	memcpy(&id, value, 4);
	const StreamUnit *unit = STREAM_GetStreamUnitWithID(uint16_t(id));
	const dtp::UnitData *data = unit && unit->level ? unit->level->unitData : nullptr;
	float number = second ? 0.5f : 0.f;
	if (data && data->postprocessing)
		memcpy(&number, second ? static_cast<const void*>(&data->postprocessing->float128) : &data->postprocessing->dword124, 4);
	memcpy(result, &number, 4);
}

// The value of a sound group is its index, 0x5F22E0. To a value, or by one
template<SoundGroups::Control control, bool by> static void fadeGroup(void *value, int32_t, DataValue *args, void*) {
	uint32_t group;
	memcpy(&group, value, 4);
	if (by)
		gSoundGroups.Change(group, control, args[0].floatValue, args[1].floatValue);
	else
		gSoundGroups.Fade(group, control, args[0].floatValue, args[1].floatValue);
}

static void pauseGroup(void *value, int32_t, DataValue *args, void*) {
	uint32_t group;
	memcpy(&group, value, 4);
	gSoundGroups.Pause(group, args[0].boolValue != 0);
}

static void groupVolume(void *value, int32_t, DataValue*, void *result) {
	uint32_t group;
	memcpy(&group, value, 4);
	const float volume = gSoundGroups.Get(group, SoundGroups::kVolume);
	memcpy(result, &volume, 4);
}

static void setReverb(void *value, int32_t, DataValue*, void*) {
	const void *words;
	memcpy(&words, value, sizeof(words));
	if (words)
		SOUND_SetReverb(ReadReverb(words));
}

static void setReverbPreset(void *value, int32_t, DataValue*, void*) {
	uint32_t index;
	memcpy(&index, value, 4);
	if (const AudioReverb *preset = gSoundGroups.Preset(index))
		SOUND_SetReverb(*preset);
}

template<LightCommand command> static void onLight(void *value, int32_t, DataValue*, void*) {
	const uint32_t *record;
	memcpy(&record, value, sizeof(record));
	if (!record)
		return;
	dtp::LightAnimations animations;
	memcpy(&animations, record + 1, sizeof(animations));
	LIGHT_Do(record[0], command, &animations);
}

// From the value of a group or of an animation. Null if the unit is not loaded
static const dtp::UnitData::PostProcessing *lightsOf(const void *value, uint32_t& index) {
	if (!value)
		return nullptr;
	uint32_t id;
	memcpy(&id, value, 4);
	memcpy(&index, static_cast<const char*>(value) + 4 * slotScale, 4);
	const StreamUnit *unit = STREAM_GetStreamUnitWithID(int32_t(id));
	return unit && unit->IsLoaded() && unit->level->unitData ? unit->level->unitData->postprocessing : nullptr;
}

template<LightCommand command> static void onLightGroup(void *value, int32_t numArgs, DataValue *args, void*) {
	uint32_t index = 0;
	const auto *lights = lightsOf(value, index);
	if (!lights || index >= lights->numLightGroups)
		return;
	const auto& group = lights->lightGroups[index];
	const dtp::LightAnimations *animations = nullptr;
	if constexpr (command == LightCommand::ReplaceColor || command == LightCommand::ReplaceRotation) {
		lights = numArgs > 0 ? lightsOf(args[0].nativeValue, index) : nullptr;
		if (!lights || index >= lights->numLightAnimations)
			return;
		animations = lights->lightAnimations + index;
	}
	for (uint32_t i = 0; i < group.numLights; i++)
		LIGHT_Do(group.lights[i], command, animations);
	if (group.numParts)
		reportSkipped<"lights of a group that belong to other objects">();
}

static void requestCheckpoint(void*, int32_t, DataValue*, void*) { GAME_RequestCheckpoint(); }

std::vector<NativeMethod> GetGameMethods() {
	return {
		{"gamebase", 5, skipped<"function 5 of the game">}, // 0x4D5010, sends message 0x1D1
		{"gamebase", 31, requestCheckpoint}, // 0x78A690
		{"gamebase", 32, requestCheckpoint}, // 0x78A6A0, where retail does not wait for a moment without a save
		{"gamebase", 33, skipped<"the save for a New Game+">}, // 0x78A6B0
		{"gamebase", 34, hudShow},
		{"gamebase", 35, hudHide},
		{"gamebase", 36, skipped<"function 36 of the game">}, // 0x78A760, sends message 0x1C2
		{"gamebase", 37, skipped<"function 37 of the game">}, // 0x78A770, sends message 0x1C3
		{"gamebase", 43, isLoading},
		{"gamebase", 44, levelStart},
		{"gamebase", 45, levelEnter},
		{"gamebase", 46, levelGoTo},
		{"gamebase", 49, skipped<"the end of the game">}, // 0x78A820
		{"gamebase", 57, SMART_ReturnFloat},
	};
}

std::vector<NativeMethod> GetPlayerMethods() {
	using enum ObjectiveState;
	return {
		{"playerref", 0, playerGet},
		{"playerref", 2, playerIndex},
		{"playerref", 3, playerExists},
		{"playerref", 4, playerWait},

		{"objective", 2, changeState<Objective, kInProgress, false>},
		{"objective", 3, changeState<Objective, kCancelled, false>},
		{"objective", 4, changeState<Objective, kCompleted, false>},
		{"objective", 5, changeState<Objective, kFailed, false>},
		{"objective", 6, changeState<Objective, kDeleted, false>},
		{"objective", 7, changeState<Objective, kCancelled, true>},
		{"objective", 8, isInState<Objective, kNotAssigned>},
		{"objective", 9, isInState<Objective, kInProgress>},
		{"objective", 10, isInState<Objective, kCancelled>},
		{"objective", 11, isInState<Objective, kCompleted>},
		{"objective", 12, isInState<Objective, kFailed>},
		{"objective", 13, isInState<Objective, kDeleted>},

		{"objectivescriptablelocator", 2, setLocator<true>},
		{"objectivescriptablelocator", 3, setLocator<false>},

		{"augmentationupgrade", 1, testUpgrade<&PlayerAugmentations::IsInstalled>},
		{"augmentationupgrade", 2, testUpgrade<&PlayerAugmentations::CanInstall>},
		{"augmentationupgrade", 3, installUpgrade},

		// 3 also tells an instance when it is over
		{"briefing", 1, offerNextBriefing},
		{"briefing", 2, onBriefing<BRIEFING_Play>}, // 0x7CC410
		{"briefing", 4, testBriefing<BRIEFING_IsPlaying>}, // 0x7CC440
		{"briefing", 5, isAnyBriefingPlaying},
		{"briefing", 6, testBriefing<BRIEFING_WasHeard>}, // 0x7CC490
		{"briefing", 7, onBriefing<BRIEFING_Stop>}, // 0x7CC4C0

		{"scaleformmovie", 1, doNothing}, // 0x7CFFC0 only loads the movie ahead. Here it is when it starts
		{"health", 6, skipped<"function 6 of a health value">}, // 0x4D8C60 sends message 0x16
		{"defendpoint", 0, skipped<"a place for people to defend">}, // 0x7CC910
		{"defendpoint", 1, skipped<"a place for people to defend">}, // 0x7CC960

		{"conversation", 1, startConversation},

		{"conversation", 2, conversationSymbol},
		{"conversation", 3, conversationPerson},
		{"unitref", 6, levelNumber<false>},
		{"unitref", 7, levelNumber<true>},

		{"action", 0, actionEquals},
		{"action", 1, isActionOfKind},
		{"aimanager", 5, skipped<"a list of people for the AI">},
		{"aimanager", 6, skipped<"a list of people for the AI">},
		{"aimanager", 8, skipped<"a list of people for the AI">},
		{"aimanager", 9, skipped<"a list of people for the AI">},
		{"aimanager", 16, skipped<"function 16 of the AI">}, // 0x7CBF00
		{"npcinteraction", 1, skipped<"another voice for a person">}, // 0x7CE890

		{"scenarioref", 1, ScenarioRefGet},
		{"globalsref", 0, globalsGet},
		{"instanceref", 3, instanceSpawn},

		{"radarmanager", 0, skipped<"the radar">},
		{"radarmanager", 1, skipped<"the radar">},
		{"radarmanager", 2, skipped<"the radar">},
		{"radarmanager", 3, skipped<"the radar">},
		{"radarmanager", 4, skipped<"the radar">},
		{"globaleffect", 0, isNotFading}, // 0x4D8990
		{"globaleffect", 1, fadeSeconds<true>}, // 0x4D89A0
		{"globaleffect", 2, fadeSeconds<false>}, // 0x4D89C0
		{"globaleffect", 3, fadeSlot}, // 0x4D89E0
		{"globaleffect", 4, fadeFrames<true>}, // 0x4D8A10
		{"globaleffect", 5, fadeFrames<false>}, // 0x4D8A30
		{"soundgroup", 1, fadeGroup<SoundGroups::kVolume, false>}, // 0x4E02B0
		{"soundgroup", 2, fadeGroup<SoundGroups::kPitch, false>},
		{"soundgroup", 3, fadeGroup<SoundGroups::kFilter, false>},
		{"soundgroup", 4, fadeGroup<SoundGroups::kVolume, true>},
		{"soundgroup", 5, fadeGroup<SoundGroups::kPitch, true>},
		{"soundgroup", 6, fadeGroup<SoundGroups::kFilter, true>},
		{"soundgroup", 7, pauseGroup}, // 0x4E03D0
		{"soundgroup", 8, fadeGroup<SoundGroups::kReverb, false>},
		{"soundgroup", 9, groupVolume}, // 0x4E03F0
		{"trophy", 0, skipped<"a trophy">},
		{"trophy", 7, skipped<"function 7 of a trophy">}, // 0x7D8610
		{"reverb", 1, setReverb}, // 0x4DF530
		{"reverbpreset", 1, setReverbPreset}, // 0x4DF540
		{"globalparams", 0, skipped<"a change of the global render parameters">},
		{"deferredlight", 0, onLight<LightCommand::StartColor>}, // 0x7CCA10
		{"deferredlight", 1, onLight<LightCommand::StopColor>}, // 0x7CCA40
		{"deferredlight", 2, onLight<LightCommand::ReplaceColor>}, // 0x7CCA60
		{"deferredlight", 3, onLight<LightCommand::StartRotation>}, // 0x7CCAA0
		{"deferredlight", 4, onLight<LightCommand::StopRotation>}, // 0x7CCAD0
		{"deferredlight", 5, onLight<LightCommand::ReplaceRotation>}, // 0x7CCAF0
		{"deferredobjgroup", 0, onLightGroup<LightCommand::StartColor>}, // 0x7CCC00
		{"deferredobjgroup", 1, onLightGroup<LightCommand::StopColor>}, // 0x7CCCA0
		{"deferredobjgroup", 2, onLightGroup<LightCommand::ReplaceColor>}, // 0x7CCD40
		{"deferredobjgroup", 3, onLightGroup<LightCommand::StartRotation>}, // 0x7CCE10
		{"deferredobjgroup", 4, onLightGroup<LightCommand::StopRotation>}, // 0x7CCEB0
		{"deferredobjgroup", 5, onLightGroup<LightCommand::ReplaceRotation>}, // 0x7CCF50
		{"light", 1, skipped<"switching a light">}, // 0x4D9BB0, of the tables in the ADMD, which we do not draw
		{"sequencergraph", 0, sequencerEquals},
		{"sequencergraph", 1, onSequencer<SEQUENCER_Start>},
		{"sequencergraph", 2, onSequencer<SEQUENCER_Stop>},
		{"sequencergraph", 3, sequencerSend},
		{"sequencergraph", 4, sequencerIsPlaying},
		{"sequencergraph", 5, pauseSequencer<true>},
		{"sequencergraph", 6, pauseSequencer<false>},

		{"mission", 2, isInState<Mission, kNotAssigned>},
		{"mission", 3, isInState<Mission, kInProgress>},
		{"mission", 4, isInState<Mission, kCancelled>},
		{"mission", 5, isInState<Mission, kCompleted>},
		{"mission", 6, isInState<Mission, kFailed>},
		{"mission", 8, changeState<Mission, kInProgress, true>},
		{"mission", 9, changeState<Mission, kCompleted, true>},
		{"mission", 10, changeState<Mission, kFailed, true>},
		{"mission", 11, changeState<Mission, kDeleted, true>},
		{"mission", 12, changeState<Mission, kCancelled, false>},
	};
}
