#include <cstdlib>
#include <cstring>
#include "Subtitles.h"
#include "cdcSound/Speech.h"

// Differs from retail: lines of conversations are shown here too, as there is no movie that shows
// who speaks, and lines are not refused during a briefing (kinds above 1 in retail).

Subtitles& Subtitles::Get() {
	static Subtitles subtitles;
	return subtitles;
}

// "First.//(2.5)\Second.//(4)\Third." Each piece but the last says when it ends
std::vector<Subtitles::Piece> Subtitles::split(const char *text) {
	std::vector<Piece> pieces;
	while (text && *text) {
		const char *end = strstr(text, ")\\");
		std::string piece = end ? std::string(text, end) : std::string(text);
		text = end ? end + 2 : nullptr;
		float until = 0.f;
		if (const size_t mark = piece.find("//("); mark != std::string::npos) {
			until = float(atof(piece.c_str() + mark + 3));
			piece.resize(mark);
		}
		pieces.push_back({std::move(piece), until});
	}
	return pieces;
}

bool Subtitles::Show(uint32_t id, const char *text, uint32_t kind, const std::shared_ptr<cdc::Speech>& voice) { // 0x810750
	if (kind >= numKinds)
		return false;
	std::vector<Piece> pieces = split(text);
	if (pieces.empty())
		return false;
	if (!lines.empty()) {
		Line& shown = lines.front();
		if (shown.kind < kind)
			return false;
		if (shown.id == id && shown.hasVoice == bool(voice) && shown.voice.lock() == voice)
			return false;
		if (shown.kind > kind)
			lines.clear();
	}
	// Said again: it starts over with the new voice
	lines.remove_if([&](const Line& line) { return line.id == id; });
	lines.push_front({id, kind, std::move(pieces), voice, bool(voice)});
	return true;
}

void Subtitles::Update(float seconds) {
	for (auto it = lines.begin(); it != lines.end();) {
		Line& line = *it;
		const auto voice = line.voice.lock();
		if (line.hasVoice) {
			if (!voice || !voice->IsPlaying()) {
				it = lines.erase(it);
				continue;
			}
			if (float time; voice->GetTime(time))
				line.time = time;
			else
				line.time += seconds;
			// Not when it is too far away to be heard
			const float volume = voice->GetVolume();
			if (line.audible ? volume <= .06f : volume >= .09f)
				line.audible = !line.audible;
		} else if ((line.time += seconds) >= secondsWithoutVoice) {
			it = lines.erase(it);
			continue;
		}
		while (line.piece + 1 < line.pieces.size() && line.pieces[line.piece].until > 0.f && line.time >= line.pieces[line.piece].until)
			line.piece++;
		++it;
	}
}

const std::string& Subtitles::Text() const {
	static const std::string nothing;
	if (lines.empty() || !lines.front().audible)
		return nothing;
	return lines.front().pieces[lines.front().piece].text;
}
