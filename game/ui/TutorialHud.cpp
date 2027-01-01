#include <cstdio>
#include <cstdlib>
#include <string>
#include "TutorialHud.h"
#include "Movie/EngineMenu.h"
#include "Movie/Tutorial.h"
#include "cdcLocale/localstr.h"
#include "cdcObjects/ObjectScreen.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/DTPTypes.h"
#include "game/dtp/gfxvideo.h"
#include "game/video/VideoPlayer.h"
#include "input/PCMouseKeyboard.h"

using namespace icarus::movie;

static std::string textOf(uint16_t id) {
	const char *text = id ? localstr_get(id) : nullptr;
	return text ? text : "";
}

static std::string textOf(const char *text) { return text ? text : ""; }

// The names of the game's logic inputs that tutorials mention
static uint32_t keyOfAction(const cdc::Keybinds& keys, const std::string& name) {
	static constexpr struct { const char *name; cdc::EKeyboard key; } actions[] {
		{"Action", cdc::Keyboard_Action},
		{"Cover", cdc::Keyboard_Cover},
		{"Crouch", cdc::Keyboard_Crouch},
		{"Jump", cdc::Keyboard_Jump},
		{"MovementBack", cdc::Keyboard_MovementBackward},
		{"MovementForward", cdc::Keyboard_MovementForward},
		{"MovementLeft", cdc::Keyboard_MovementLeft},
		{"MovementRight", cdc::Keyboard_MovementRight},
		{"Sprint", cdc::Keyboard_Sprint},
		{"WeaponFire", cdc::Keyboard_WeaponFire},
	};
	for (const auto& action : actions)
		if (name == action.name)
			return keys.keybinds[action.key].keycode[0];
	return 0;
}

TutorialHud::TutorialHud(uint32_t id) : movie(std::make_unique<EngineMenu>()), id(id) {}

TutorialHud::~TutorialHud() {
	if (IsWatched())
		icarus::video::stopMovieVideo();
}

std::unique_ptr<TutorialHud> TutorialHud::Open(ID3D11DeviceContext *context, MenuSettings *settings,
	const cdc::Keybinds& keys, uint32_t id) {
	const auto *data = DTPDataSection::getPointer(id) ? cdc::getDtp<dtp::Tutorial>(id) : nullptr;
	const auto *video = data && DTPDataSection::getPointer(data->video) ? cdc::getDtp<dtp::GfxVideo>(data->video) : nullptr;
	if (!video || !video->path) {
		fprintf(stderr, "Tutorial %x: its data is missing\n", id);
		return nullptr;
	}
	Tutorial::Content content;
	content.title = textOf(data->stridx_title);
	content.file = video->path;
	for (uint32_t i = 0; i < video->numCues; i++)
		for (uint32_t j = 0; j < video->cues[i].numActions; j++) {
			const auto& action = video->cues[i].actions[j];
			content.cues.push_back({video->cues[i].time / 1000., textOf(action.action), textOf(action.console), textOf(action.pc)});
		}
	const bool subtitles = settings->value("Subtitle") != 0;
	for (uint32_t i = 0; subtitles && i < video->numTracks; i++) {
		const auto& track = video->tracks[i];
		if (track.isSpeech && track.language == 0) { // TODO: other languages
			for (uint32_t j = 0; j < track.numSubtitles; j++)
				content.lines.push_back({track.subtitles[j].start / 1000., track.subtitles[j].end / 1000., textOf(track.subtitles[j].stridx_text)});
			break;
		}
	}

	auto hud = std::make_unique<TutorialHud>(id);
	const Tutorial::Video player {
		[videoId = data->video] { return icarus::video::playInMovie(videoId); },
		[] { icarus::video::stopMovieVideo(); }
	};
	hud->tutorial = std::make_unique<Tutorial>(hud->movie->movie().runtime, std::move(content), player);
	hud->movie->service = [tutorial = hud->tutorial.get()](const std::string& name, const std::vector<MovieValue>& args, MovieValue& result) {
		return tutorial->service(name, args, result);
	};
	hud->movie->movie().host.keyName = [&keys](const std::string& code, bool isAction) {
		const uint32_t key = isAction ? keyOfAction(keys, code) : uint32_t(std::atoi(code.c_str()));
		return key ? EngineMenu::nameOfKey(key) : std::string();
	};
	ObjectScreen screen {};
	screen.kind = ObjectScreen::None;
	screen.movie = 28524;
	screen.file = "tutorialvolume";
	std::string error;
	if (!hud->movie->initialize(context, false, 0, settings, nullptr, &screen))
		return nullptr;
	if (!hud->tutorial->open(error)) {
		fprintf(stderr, "Tutorial %x: %s\n", id, error.c_str());
		return nullptr;
	}
	return hud;
}

void TutorialHud::Check(bool worked, const char *reason) {
	if (!worked && !failed) {
		fprintf(stderr, "Tutorial %x: %s\n", id, reason);
		failed = true;
	}
}

bool TutorialHud::IsWatched() const { return tutorial && tutorial->state() == Tutorial::Watching; }
bool TutorialHud::IsClosed() const { return failed || !movie->active() || !tutorial || tutorial->state() == Tutorial::Closed; }

void TutorialHud::Watch() {
	std::string error;
	Check(tutorial->watch(error), error.c_str());
}

void TutorialHud::Skip() {
	std::string error;
	Check(tutorial->skip(error), error.c_str());
}

void TutorialHud::Draw(float seconds) {
	const auto video = icarus::video::movieVideo();
	std::string error;
	Check(tutorial->update(video.picture != nullptr, !video.plays, video.seconds, error), error.c_str());
	movie->setVideo(video.picture);
	movie->draw(seconds);
}
