#pragma once
#include "CinematicStream.h"

// The cinematics of the game, see Cinematic.h. Graphs and scripts use them through g_cinematics.
void CINEMATIC_Update(float seconds);
void CINEMATIC_Destroy();
void CINEMATIC_SetPaused(bool paused); // each frame, for the sound

// Where the camera of a cinematic is, null if none has one now
const CinematicView *CINEMATIC_GetView();
bool CINEMATIC_Moves(uint32_t instance); // whether one has it now
void CINEMATIC_Skip(); // that one, if no graph would wait for ever
