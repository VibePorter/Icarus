#include "ObjectScreen.h"
#include "UberObjectState.h"
#include "cdc/dtp/objecttypes/uberobject.h"
#include <cstdio>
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

ObjectScreen::Kind SCREEN_GetKind(const char *path) {
	static constexpr struct { const char *folder; ObjectScreen::Kind kind; } kinds[] = {
		{"scaleform\\inworld\\keypads\\", ObjectScreen::Keypad},
		{"scaleform\\inworld\\readables\\newsreader\\", ObjectScreen::Newspaper},
		{"scaleform\\inworld\\readables\\ireader\\", ObjectScreen::EBook},
	};
	for (auto& entry : kinds)
		if (path && !std::strncmp(path, entry.folder, std::strlen(entry.folder)))
			return entry.kind;
	return ObjectScreen::None;
}

uint32_t SCREEN_ClosedTrigger(ObjectScreen::Kind kind) {
	return kind == ObjectScreen::Newspaper || kind == ObjectScreen::EBook ? UberObjectState::ReaderClosed : UberObjectState::ScreenClosed;
}

bool SCREEN_Accepts(const ObjectScreen& screen, const std::string& code) {
	return !screen.code.empty() && screen.code == code;
}

// The first one whose condition holds
template<class T>
static const T *choose(const T *articles, uint32_t count) {
	static bool reported = false;
	for (uint32_t i = 0; i < count; i++) {
		if (!articles[i].hasCondition)
			return &articles[i];
		if (!std::exchange(reported, true)) // TODO: 0x6547F0
			fprintf(stderr, "Newspaper: articles with a condition are not implemented and skipped\n");
	}
	return nullptr;
}

bool SCREEN_ChooseNews(const dtp::Newspaper& paper, NewsPage& page) {
	auto *main = choose(paper.mainArticles, paper.numMainArticles);
	auto *secondary = choose(paper.secondaryArticles, paper.numSecondaryArticles);
	if (!main || !secondary)
		return false;
	auto copy = [](const dtp::NewsImage *images, uint32_t count) { // the others stay empty in the game
		std::vector<NewsPage::Picture> result;
		for (uint32_t i = 0; i < count; i++)
			if (images[i].texture && images[i].name && *images[i].name)
				result.push_back({images[i].name, images[i].texture});
		return result;
	};
	page = {paper.stridx_name, main->stridx_headline, main->stridx_text, secondary->stridx_headline, secondary->stridx_text,
		copy(main->images, main->numImages), copy(paper.ads, paper.numAds)};
	return true;
}
