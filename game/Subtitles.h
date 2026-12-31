#pragma once
#include <cstdint>
#include <list>
#include <memory>
#include <string>
#include <vector>

namespace cdc { class Speech; }

// Which text of what people say is shown (singleton 0x1CAD3C0). Drawing it is up to the caller.
class Subtitles {
	struct Piece {
		std::string text;
		float until; // seconds since the start of the line, 0 to stay
	};
	struct Line {
		uint32_t id;
		uint32_t kind;
		std::vector<Piece> pieces;
		std::weak_ptr<cdc::Speech> voice;
		bool hasVoice;
		bool audible = true;
		float time = 0.f;
		size_t piece = 0;
	};
	std::list<Line> lines; // the first one is shown, the others wait for its end

	static std::vector<Piece> split(const char *text);
public:
	static constexpr uint32_t numKinds = 8; // a lower one is more important
	static constexpr float secondsWithoutVoice = 6.f; // not from retail, where every line has a voice

	// The line is shown until its voice ends. False if something more important is shown
	bool Show(uint32_t id, const char *text, uint32_t kind, const std::shared_ptr<cdc::Speech>& voice);
	void Clear() { lines.clear(); }
	void Update(float seconds); // 0 while paused. Lines with a voice follow its time instead
	const std::string& Text() const; // empty for nothing

	static Subtitles& Get();
};
