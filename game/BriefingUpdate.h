#pragma once
#include <cstdint>

// The briefings of the game, see Conversation.h. The ids are those of their data.
void BRIEFING_Play(uint32_t id);
void BRIEFING_Stop(uint32_t id);
void BRIEFING_OfferNext(); // the player decides whether the next one is played
bool BRIEFING_IsPlaying(uint32_t id);
bool BRIEFING_IsAnyPlaying();
bool BRIEFING_WasHeard(uint32_t id);

void BRIEFING_UseCommentary(bool use); // by the developers, an option of the player
void BRIEFING_Trigger(); // the player wants to hear or stop the commentary that is offered

// What the player can answer. The places are those of Conversation::Option
struct BriefingOption {
	bool exists = false, active = false;
	const char *label = "", *text = ""; // until the next BRIEFING_Update
};
bool BRIEFING_GetOptions(BriefingOption (&options)[4]); // false if there is nothing to choose
void BRIEFING_ActivateOption(uint32_t place);
void BRIEFING_AcceptOption(); // the active one

void BRIEFING_Update(float seconds); // by SEQUENCER_Update
void BRIEFING_Destroy();
