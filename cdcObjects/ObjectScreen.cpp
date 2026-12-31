#include "ObjectScreen.h"
#include "UberObjectState.h"
#include "cdc/dtp/objecttypes/uberobject.h"
#include <cstdio>
#include <cstring>
#include <optional>
#include <set>
#include <utility>

static std::optional<ObjectScreen> current;
static std::set<uint32_t> readMails;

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
		{"scaleform\\inworld\\computers\\authentication\\", ObjectScreen::Login},
		{"scaleform\\inworld\\computers\\os\\", ObjectScreen::StartUp},
		{"scaleform\\inworld\\computers\\mailbox\\", ObjectScreen::Mailbox},
	};
	for (auto& entry : kinds)
		if (path && !std::strncmp(path, entry.folder, std::strlen(entry.folder)))
			return entry.kind;
	return ObjectScreen::None;
}

bool SCREEN_AreEnough(const std::vector<const char*>& paths) {
	auto startsWith = [](const char *path, const char *folder) { return !std::strncmp(path, folder, std::strlen(folder)); };
	bool any = false;
	for (const char *path : paths) {
		if (SCREEN_GetKind(path) != ObjectScreen::None)
			any = true;
		else if (path && startsWith(path, "scaleform\\inworld\\computers\\") && !startsWith(path, "scaleform\\inworld\\computers\\hacking\\"))
			return false;
	}
	return any;
}

bool SCREEN_WasRead(uint32_t mail) { return readMails.count(mail) != 0; }
bool SCREEN_MarkRead(uint32_t mail) { return readMails.insert(mail).second; }
void SCREEN_ForgetMails() { readMails.clear(); }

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
