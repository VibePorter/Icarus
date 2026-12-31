#pragma once
#include <cstdint>
#include <string>

// The screen of an object that the player uses now, for example of a keypad. An action of the object opens
// it, the main loop shows it, and what happens on it goes back to the object as a trigger.
// Only keypads are supported. TODO: computers, hacking, newspapers and terminals
struct ObjectScreen {
	uint32_t object; // id of the composite's instance
	uint32_t section;
	uint32_t movie; // section id, in the file of the object
	std::string file; // name of the object
	std::string code; // that unlocks it, empty if none does
};

void SCREEN_Open(ObjectScreen screen); // instead of another
void SCREEN_Close(uint32_t object, uint32_t section); // if it is open
void SCREEN_CloseAll(uint32_t object);
const ObjectScreen *SCREEN_Get(); // null if there is none

bool SCREEN_IsKeypad(const char *path); // of the movie. Null is none
bool SCREEN_Accepts(const ObjectScreen& screen, const std::string& code); // 0x7F0CF0
