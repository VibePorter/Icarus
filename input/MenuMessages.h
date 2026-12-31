#pragma once
// EngineMenu::message takes Win32 messages. Elsewhere, SDL events are translated to them.
#ifndef _WIN32
#include <algorithm>
#include <cstdint>
#include <SDL3/SDL.h>

namespace icarus::menu {

enum : uint32_t {
	KillFocus = 0x0008,
	KeyDown = 0x0100,
	KeyUp = 0x0101,
	SysKeyDown = 0x0104,
	SysKeyUp = 0x0105,
	MouseMove = 0x0200,
	LeftDown = 0x0201,
	LeftUp = 0x0202,
	MouseWheel = 0x020A
};

struct Message {
	uint32_t message = 0; // 0 if the event means nothing to a menu
	uintptr_t wparam = 0;
	intptr_t lparam = 0;
};

inline uintptr_t virtualKey(SDL_Keycode key) {
	if (key >= SDLK_A && key <= SDLK_Z) return key - SDLK_A + 'A';
	if (key >= SDLK_0 && key <= SDLK_9) return key;
	switch (key) {
	case SDLK_BACKSPACE: return 0x08;
	case SDLK_TAB: return 0x09;
	case SDLK_RETURN: case SDLK_KP_ENTER: return 0x0D;
	case SDLK_LSHIFT: case SDLK_RSHIFT: return 0x10;
	case SDLK_LCTRL: case SDLK_RCTRL: return 0x11;
	case SDLK_ESCAPE: return 0x1B;
	case SDLK_SPACE: return 0x20;
	case SDLK_PAGEUP: return 0x21;
	case SDLK_PAGEDOWN: return 0x22;
	case SDLK_END: return 0x23;
	case SDLK_HOME: return 0x24;
	case SDLK_LEFT: return 0x25;
	case SDLK_UP: return 0x26;
	case SDLK_RIGHT: return 0x27;
	case SDLK_DOWN: return 0x28;
	case SDLK_DELETE: return 0x2E;
	default: return 0;
	}
}

inline intptr_t packPoint(float x, float y) {
	return intptr_t(uint32_t(uint16_t(int16_t(x))) | uint32_t(uint16_t(int16_t(y))) << 16);
}

inline Message translate(const SDL_Event& event) {
	switch (event.type) {
	case SDL_EVENT_WINDOW_FOCUS_LOST:
		return {KillFocus, 0, 0};
	case SDL_EVENT_KEY_DOWN:
	case SDL_EVENT_KEY_UP: {
		const uintptr_t key = virtualKey(event.key.key);
		if (!key) return {};
		const bool down = event.type == SDL_EVENT_KEY_DOWN;
		// bit 30: the key was down before
		return {down ? KeyDown : KeyUp, key, down && !event.key.repeat ? 0 : intptr_t(1) << 30};
	}
	case SDL_EVENT_MOUSE_MOTION:
		return {MouseMove, 0, packPoint(event.motion.x, event.motion.y)};
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP:
		if (event.button.button != SDL_BUTTON_LEFT) return {};
		return {event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? LeftDown : LeftUp, 0,
			packPoint(event.button.x, event.button.y)};
	case SDL_EVENT_MOUSE_WHEEL:
		return {MouseWheel, uintptr_t(uint32_t(uint16_t(int16_t(std::clamp(event.wheel.y, -100.f, 100.f) * 120))) << 16), 0};
	default:
		return {};
	}
}

}

// The names of windows.h, for code that is shared with Windows
#define WM_KILLFOCUS icarus::menu::KillFocus
#define WM_KEYDOWN icarus::menu::KeyDown
#define WM_KEYUP icarus::menu::KeyUp
#define WM_SYSKEYDOWN icarus::menu::SysKeyDown
#define WM_SYSKEYUP icarus::menu::SysKeyUp
#define WM_MOUSEMOVE icarus::menu::MouseMove
#define WM_LBUTTONDOWN icarus::menu::LeftDown
#define WM_LBUTTONUP icarus::menu::LeftUp
#define WM_MOUSEWHEEL icarus::menu::MouseWheel
#define GET_X_LPARAM(value) int(int16_t(uint32_t(value) & 0xffff))
#define GET_Y_LPARAM(value) int(int16_t(uint32_t(value) >> 16))
#define GET_WHEEL_DELTA_WPARAM(value) int(int16_t(uint32_t(value) >> 16))
#define WHEEL_DELTA 120
#define MK_LBUTTON 1
#define MAKELPARAM(x, y) icarus::menu::packPoint(float(x), float(y))
#define VK_RETURN 0x0D
#define VK_ESCAPE 0x1B
#define VK_UP 0x26
#define VK_DOWN 0x28
#endif
