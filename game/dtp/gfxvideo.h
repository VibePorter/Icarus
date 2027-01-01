#pragma once
#include <cstdint>

// Videos of movies and sequencer graphs, and the tutorials that show some of them
namespace dtp {

struct GfxVideoAction {
	const char *action; // 0, add, tap, hold, release, remove or clear
	const char *console; // 4, an input like #A:Jump, or the number of a prompt
	const char *pc; // 8
	uint32_t dwordC;
};

struct GfxVideoCue { // in the order of their times, see 0x812C30
	uint32_t dword0;
	int32_t time; // 4, in milliseconds
	GfxVideoAction *actions; // 8
	uint32_t numActions; // C
};

struct GfxVideoSubtitle {
	int32_t start, end; // 0, in milliseconds
	uint16_t stridx_text; // 8
	uint16_t wordA;
};

struct GfxVideoTrack {
	uint32_t dword0, dword4, dword8;
	void *ptrC; // null where records are converted
	uint8_t isSpeech; // 10, of one language. Else music and effects
	uint8_t byte11[3];
	uint32_t language; // 14, 0 is English
	float volume; // 18
	uint32_t dword1C;
	GfxVideoSubtitle *subtitles; // 20
	uint32_t numSubtitles; // 24
};

struct GfxVideo { // for example DTP 7CF7
	const char *directory; // 0
	const char *path; // 4, of the source, an AVI file
	const char *fullPath; // 8
	GfxVideoTrack *tracks; // C
	uint32_t numTracks; // 10
	GfxVideoCue *cues; // 14
	uint32_t numCues; // 18
};

struct Tutorial { // for example DTP 7EAD
	uint16_t stridx_title; // 0
	uint16_t word2;
	uint32_t video; // 4, DTP id
	uint8_t byte8;
	uint8_t byte9[3];
};

#if UINTPTR_MAX == 0xFFFFFFFF
static_assert(sizeof(GfxVideoAction) == 0x10 && sizeof(GfxVideoCue) == 0x10 && sizeof(GfxVideoTrack) == 0x28 && sizeof(GfxVideo) == 0x1C);
#endif
static_assert(sizeof(GfxVideoSubtitle) == 0xC && sizeof(Tutorial) == 0xC);

}
