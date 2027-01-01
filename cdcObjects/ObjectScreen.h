#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace dtp { struct Newspaper; struct NewsArticle; }

// What an electronic newspaper shows, as string indices and textures
struct NewsPage {
	struct Picture {
		std::string name; // by which the movie asks for it
		uint32_t texture; // section id
	};
	uint16_t name = 0, headline = 0, text = 0, secondHeadline = 0, secondText = 0;
	std::vector<Picture> pictures, ads;
};

struct BookPage {
	uint16_t title = 0, text = 0;
};

// An e-mail of a computer
struct ScreenMail {
	uint32_t id; // DTP id
	uint16_t from, to, subject, text; // string indices
	uint32_t type;
	uint32_t picture; // of the sender, a texture's section id. 0 for none
	bool read; // before
	bool hasReaction;
	uint32_t reaction; // smartscript DTP id
};

// The screen of an object that the player uses now, for example of a keypad. An action of the object opens
// it, the main loop shows it, and what happens on it goes back to the object as a trigger.
// TODO: hacking, the shop, and the security hub of computers
struct ObjectScreen {
	enum Kind { None, Keypad, Newspaper, EBook, Login, StartUp, Mailbox }; // a computer has the last three

	uint32_t object; // id of the composite's instance
	uint32_t section;
	uint32_t movie; // section id, in the file of the object
	std::string file; // name of the object
	std::string code; // that unlocks it, empty if none does
	Kind kind = Keypad;
	NewsPage news;
	BookPage book;
	uint16_t username = 0; // string index, already filled in
	bool canBeHacked = false;
	std::vector<ScreenMail> mails;

	bool IsComputer() const { return kind >= Login; }
	bool IsOnDevice() const { return kind == Keypad || IsComputer(); } // others cover the picture
};

void SCREEN_Open(ObjectScreen screen); // instead of another
void SCREEN_Close(uint32_t object, uint32_t section); // if it is open
void SCREEN_CloseAll(uint32_t object);
const ObjectScreen *SCREEN_Get(); // null if there is none

ObjectScreen::Kind SCREEN_GetKind(const char *path); // of the movie. Null is none
// Whether an object with these screens can be used. Without this check, which retail doesn't need, it would
// wait forever for a screen that is missing here. Hacking can be left out, as the player has to ask for it
bool SCREEN_AreEnough(const std::vector<const char*>& paths);
bool SCREEN_WasRead(uint32_t mail);
bool SCREEN_MarkRead(uint32_t mail); // whether it is the first time
void SCREEN_ForgetMails(); // for a new game
uint32_t SCREEN_ClosedTrigger(ObjectScreen::Kind kind); // that tells the object that the player left
bool SCREEN_Accepts(const ObjectScreen& screen, const std::string& code); // 0x7F0CF0

// 0x7F7890. False if no main or no secondary article is for the player now, the movie then shows none.
bool SCREEN_ChooseNews(const dtp::Newspaper& paper, NewsPage& page);
