#include "ObjectScreen.h"
#include <cstring>
#include <optional>
#include <utility>

static std::optional<ObjectScreen> current;

void SCREEN_Open(ObjectScreen screen) { current = std::move(screen); }

void SCREEN_Close(uint32_t object, uint32_t section) {
	if (current && current->object == object && current->section == section)
		current.reset();
}

void SCREEN_CloseAll(uint32_t object) {
	if (current && current->object == object)
		current.reset();
}

const ObjectScreen *SCREEN_Get() { return current ? &*current : nullptr; }

bool SCREEN_IsKeypad(const char *path) {
	static constexpr char folder[] = "scaleform\\inworld\\keypads\\";
	return path && !std::strncmp(path, folder, sizeof(folder) - 1);
}

bool SCREEN_Accepts(const ObjectScreen& screen, const std::string& code) {
	return !screen.code.empty() && screen.code == code;
}
