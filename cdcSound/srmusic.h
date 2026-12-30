#pragma once

void SRMUSIC_LoadMusic(int slotIndex, const char *name, int fadingDownFrames, int fadingUpFrames);
void SRMUSIC_StopMusic();

// The same for scripts, which can name a song or slot that doesn't exist. A song that already plays in
// the slot goes on. TODO: fading, both change at once
bool SRMUSIC_PlayMusic(int slotIndex, const char *name, int fadingDownFrames, int fadingUpFrames);
void SRMUSIC_StopMusic(int slotIndex, int fadingDownFrames);

void SRMUSIC_buildMenu();
