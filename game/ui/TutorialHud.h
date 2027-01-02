#pragma once
#include <cstdint>
#include <memory>

class Overlay;
namespace cdc { struct Keybinds; }
namespace icarus::movie { class EngineMenu; class Tutorial; class MenuSettings; }

// A tutorial of a script, see TUTORIAL_Get: a prompt over the game, and its video once the player asks for it.
// The game has to be paused while that is watched.
class TutorialHud {
	std::unique_ptr<icarus::movie::EngineMenu> movie;
	std::unique_ptr<icarus::movie::Tutorial> tutorial;
	uint32_t id;
	bool failed = false;

	void Check(bool worked, const char *reason);
public:
	// Null if something is missing, which is reported. The keys have to outlive it
	static std::unique_ptr<TutorialHud> Open(Overlay& overlay, icarus::movie::MenuSettings *settings,
		const cdc::Keybinds& keys, uint32_t id);
	TutorialHud(uint32_t id);
	~TutorialHud(); // also stops the video
	uint32_t Id() const { return id; }
	bool IsWatched() const;
	bool IsClosed() const;
	void Watch();
	void Skip();
	void Draw(float seconds);
};
