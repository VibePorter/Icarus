#include <cstring>
#include "PlayerControls.h"
#include "LogicInput.h"
#include "cdcResource/DTPTypes.h"
#include "game/dtp/playercontrols.h"

static bool isFor(const char *name, Control control) {
	struct Name { Control control; const char *name; };
	static constexpr Name names[] = {
		{Control::Walk, "locomotionwalk"}, {Control::Strafe, "locomotionstrafe"},
		{Control::LookSideways, "locomotionyawcontrol_mouse"}, {Control::LookUp, "locomotionpitchcontrol_mouse"},
		{Control::Jump, "locomotionjump"}, {Control::Crouch, "locomotioncrouch"}, {Control::Sprint, "locomotionsprintenter"},
		{Control::Fire, "weaponfire"}, {Control::Reload, "weaponreload"}, {Control::Holster, "weaponholsterdrawtoggle"},
		{Control::Cover, "coverenter"},
		// One key does all of these here
		{Control::Use, "useitem"}, {Control::Use, "contextualactiondefault"}, {Control::Use, "pickupitem"},
		{Control::Use, "conversationenter"}, {Control::Use, "talk"},
	};
	for (const Name& entry : names)
		if (entry.control == control && !std::strcmp(entry.name, name))
			return true;
	return false;
}

bool CONTROLS_Allows(uint32_t inputMap, Control control) {
	const auto *map = inputMap ? cdc::getDtp<dtp::InputMap>(inputMap) : nullptr;
	if (!map)
		return true;
	bool known = false;
	for (uint32_t i = 0; i < map->numInputs; i++)
		if (const auto *input = cdc::getDtp<LogicInputBlob>(map->inputs[i]); input && input->name) {
			known = true;
			if (isFor(input->name, control))
				return true;
		}
	return !known; // the logic inputs are not loaded
}

bool HUD_Shows(uint32_t table, uint32_t group, HudPart part) {
	const auto *data = table ? cdc::getDtp<dtp::HudGroups>(table) : nullptr;
	if (!data)
		return true;
	for (uint32_t i = 0; i < data->numGroups; i++) {
		const dtp::HudGroup& entry = data->groups[i];
		for (uint32_t j = 0; entry.id == group && j < entry.numEntries; j++)
			if (const dtp::HudMovie *movie = entry.entries[j].movie; movie && !movie->type && movie->index && *movie->index == uint32_t(part))
				return true;
	}
	return false;
}
