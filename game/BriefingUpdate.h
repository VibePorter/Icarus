#pragma once
#include <cstdint>

class Instance;

// The briefings of the game, see Conversation.h. The ids are those of their data.
void BRIEFING_Play(uint32_t id);
void BRIEFING_Stop(uint32_t id);
void BRIEFING_OfferNext(); // the player decides whether the next one is played
bool BRIEFING_IsPlaying(uint32_t id);
bool BRIEFING_IsAnyPlaying();
bool BRIEFING_WasHeard(uint32_t id);

void BRIEFING_UseCommentary(bool use); // by the developers, an option of the player
void BRIEFING_Trigger(); // the player wants to hear or stop the commentary that is offered

// Conversations of people in the level. An instance stands for each, whose data says who takes part
void TALK_Start(const Instance& talk, bool resumes); // from the place where it was left
void TALK_Start(uint32_t talk); // from its beginning. Nothing happens if the instance is not there
uint16_t TALK_Symbol(uint32_t talk); // the name of its conversation for scripts, or 0
void TALK_Stop(uint32_t talk);
void TALK_Leave(uint32_t talk); // its place is remembered

// What the player can answer, also in conversations. The places are those of Conversation::Option
struct BriefingOption {
	bool exists = false, active = false;
	const char *label = "", *text = ""; // until the next BRIEFING_Update
};
bool BRIEFING_GetOptions(BriefingOption (&options)[4]); // false if there is nothing to choose
void BRIEFING_ActivateOption(uint32_t place);
void BRIEFING_AcceptOption(); // the active one

void BRIEFING_Update(float seconds); // by SEQUENCER_Update, also for conversations
void BRIEFING_Destroy();
