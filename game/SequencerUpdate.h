#pragma once
#include <cstdint>
#include "Sequencer.h"

struct StreamUnit;

// The sequencer graphs of the game, see Sequencer.h. The ids are those of the graphs' data.
void SEQUENCER_Start(uint32_t id);
void SEQUENCER_Stop(uint32_t id);
void SEQUENCER_Pause(uint32_t id, bool paused);
void SEQUENCER_SendSymbol(uint32_t id, uint16_t symbol);
bool SEQUENCER_IsPlaying(uint32_t id);

// Starts the graphs that a unit lists, once its instances exist. 0x82EBC0
void SEQUENCER_UnitLoaded(const StreamUnit& unit);
// The player is in a level and all units that come with it are loaded. 0x630A91
void SEQUENCER_LevelEntered(const StreamUnit& unit);
void SEQUENCER_UnitDumped(const StreamUnit& unit); // while it is still there. 0x82EDF0

void SEQUENCER_Reaction(uint32_t instance, uint32_t reaction); // of an uber object
// Whether a graph takes care of it when the player talks to somebody, and if they also say the usual
bool SEQUENCER_Talk(uint32_t person, bool& usual);
void SEQUENCER_BarkEnded(uint32_t person, uint32_t event);
void SEQUENCER_TalkEnded(uint32_t talk);
void SEQUENCER_Cinematic(uint32_t index, uint32_t unit, uint32_t event, uint32_t frame);
bool SEQUENCER_CanSkip(uint32_t index, uint32_t unit); // a cinematic, see Sequencer.h

// For checkpoints. False while a graph waits for something that a checkpoint does not keep
bool SEQUENCER_CanSave();
Sequencer::Saved SEQUENCER_Save();
void SEQUENCER_Restore(const Sequencer::Saved& saved); // instead of SEQUENCER_LevelEntered

void SEQUENCER_Update(float seconds); // once per frame, after the scripts
void SEQUENCER_Destroy();
SequencerHost& SEQUENCER_Host(); // for conversations, whose steps do the same things
