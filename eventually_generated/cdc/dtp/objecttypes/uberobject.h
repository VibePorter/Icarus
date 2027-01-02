#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

// An object of sections. Each section is an instance of its own with a model and a state. Offsets
// are those of the 32-bit data. Indices can be out of range in shipped objects.
// A number that steps of an object use, for example how well sound passes its closed door
struct UberObjectSetting {
	uint32_t id; // only in the list of a level
	const uint32_t *value; // null for none
};

struct UberObjectProp {
	struct Condition {
		enum Kind : uint32_t { State = 1, SectionMissing = 2, Flag = 3 };
		int32_t section; // 0
		uint32_t kind; // 4
		uint32_t sub; // 8, State: 1 if it must be a different one, Flag: the bit
		int32_t value; // C, State: the state, Flag: 0 if it must be set, 1 if not
	};
	struct Query {
		enum Op : uint32_t { All = 0, Any = 1 };
		uint32_t dword0; // 0
		uint8_t invert; // 4
		uint32_t op; // 8
		uint32_t numConditions; // C
		Condition *conditions; // 10, holds if null
	};
	struct Action {
		uint32_t kind; // 0
		uint32_t args[14]; // 4, zero in converted objects if it's a pointer, apart from step 9, which has the value itself there
	};
	struct ConditionalAction {
		uint8_t wanted; // 0
		uint32_t bit; // 4
		Action action; // 8
	};
	struct FlagCondition {
		uint32_t bit; // 0
		uint8_t wanted; // 4
	};
	// How the player uses a section. The range is in meters.
	struct Use {
		enum Kind : uint32_t { None = 0, UberObject = 4 };
		uint32_t kind; // 0
		float range; // 4
		uint32_t dword8;
		uint32_t dwordC;
		uint32_t dword10;
		uint32_t dword14;
		uint8_t needsFacing; // 18
		uint8_t byte19;
		uint32_t axis; // 1C, the side to face: X, Y, Z, -X, -Y, -Z
		uint8_t *playerActions; // 20, there is no prompt during these, 77 for a keypad
		uint32_t numPlayerActions; // 24
	};
	struct Transition {
		enum Flags : uint8_t { Animate = 1, WaitForAnimation = 2, Chance = 8, Sound = 0x10 };
		uint32_t dword0; // 0
		int32_t target; // 4
		uint8_t gap8[0x18-0x8];
		uint32_t trigger; // 18
		union { // 1C
			float seconds;
			uint32_t signal;
			uint8_t input; // for the player: 8 use, 10 (hex A) containers and drawers, 14 (hex E) weak walls
			Query *query;
			const char *message; // 0x2E, the name of a message
		};
		uint8_t byte20; // 20
		uint8_t gap21[0x2A-0x21];
		uint16_t animation; // 2A, index into Object::animations or 0xFFFF
		int32_t chance; // 2C, percent
		uint32_t sound; // 30
		uint32_t numFlagConditions; // 34
		FlagCondition *flagConditions; // 38
		uint8_t flags; // 3C
	};
	struct State {
		uint32_t gap0[3];
		uint32_t numTransitions; // C
		Transition **transitions; // 10
		uint32_t numEnterActions; // 14
		Action *enterActions; // 18
		uint32_t numLeaveActions; // 1C
		Action *leaveActions; // 20
		uint32_t numConditionalEnterActions; // 24
		ConditionalAction *conditionalEnterActions; // 28
		uint32_t numConditionalLeaveActions; // 2C
		ConditionalAction *conditionalLeaveActions; // 30
	};
	struct Screen { // 0x72CB00 finds its description
		uint32_t kind; // 0, 1 if it is given here
		uint32_t index; // 4, else in a list that all share
		uint32_t *description; // 8, DTP id of a ScaleformScreen, or null
	};
	// The section moves along an axis of a bone, see SectionMotion
	struct Motion {
		int16_t bone; // 0
		int16_t word2;
		uint32_t axis; // 4, x, y or z. A bridge has 4
		float from, to; // 8
		float speed; // 10
		float acceleration; // 14
	};
	// What happens when the object or a section loses health or is hit by something. 0x70BBB0
	struct BreakEffect {
		enum Kind : uint32_t {
			PlayAnimation = 1, // section, animation in the upper half
			FadeOut = 2, // seconds before, seconds, whether the section is removed then
			RemoveAfter = 3, // seconds
			EnterState = 4, // section, state
			SendEvent = 5,
			SpawnPiece = 6, // seconds before, description of an object
			EndEffects = 7,
			SetModel = 8, // section, model
			SetPassable = 9, // section, as step 0x52
			ShowGroup = 10, HideGroup = 11, // number from 1
			StartEffect = 12
		};
		uint32_t kind; // 0
		uint32_t args[3]; // 4, zero in converted objects if it's a pointer
		uint32_t numQueries; // 10, all have to hold
		Query **queries; // 14
	};
	struct BreakStage {
		enum Kind : uint32_t { Never = 0, HealthBelow = 1, DamageAbove = 2, DamageType = 3, HealthBelowByType = 5 };
		uint32_t kind; // 0
		union { // 4
			float limit;
			uint32_t type;
		};
		uint8_t isOtherType; // 8, for HealthBelowByType: any type but that one
		uint32_t damageType; // C
		uint32_t numEffects; // 10
		BreakEffect *effects; // 14
		uint8_t keeps; // 18, otherwise the section has no state after this
		uint8_t byte19;
		uint8_t needsPart; // 1A
		uint32_t numParts; // 1C
		uint8_t *parts; // 20, one of them has to be hit
		uint8_t needsGroup; // 24
		uint32_t numGroups; // 28
		uint8_t *groups; // 2C, one of them must not be hidden yet
		uint32_t dword30;
	};
	struct Breaking { // of the whole object. Those of sections are among them
		uint32_t numStages; // B4
		BreakStage *stages; // B8
		uint32_t flags; // BC, 1 if it has health
		float health; // C0
	};
	struct LookChange { // also the arguments of step 0x3D
		uint8_t hasParameter; // 0, of the shaders
		uint32_t parameter; // 4, its number
		uint32_t isColor; // 8, four bytes instead of four integers
		union { int32_t integers[4]; uint8_t color[4]; }; // C
		uint8_t hasTexture; // 1C
		uint32_t textureGroup; // 20, the parts that have it
		uint32_t textureSlot; // 24
		uint32_t texture; // 28
		uint8_t hasMaterial; // 2C
		uint32_t materialGroup; // 30
		uint32_t material; // 34

		float Parameter(uint32_t i) const { return isColor ? float(color[i]) / 255.f : float(integers[i]); }
	};
	struct Look { LookChange *changes; uint32_t numChanges; };
	struct SectionProp {
		uint32_t dword0;
		int16_t animationTrigger; // 4, sent to the animation graph to play something else
		uint16_t animation; // 6, played at first, 0xFFFF for none
		uint8_t choosesLoop; // 8, else the graph says whether that one repeats
		uint8_t loop; // 9
		uint8_t gapA[2];
		uint32_t numStates; // C
		State *states; // 10
		uint32_t numTransitions; // 14
		Transition *transitions; // 18
		int32_t initialState; // 1C
		uint32_t numFlags; // 20
		uint8_t *flags; // 24, initial values
		uint8_t modelIndex; // 28
		uint8_t pad29[0x38-0x29];
		uint32_t bodyFlags; // 38, 1 if physics move it, 2 if people go around it after step 0x52
		uint8_t pad3C[0x48-0x3C];
		Screen *screens; // 48
		uint32_t numScreens; // 4C
		uint32_t numBreakStages; // 50
		BreakStage **breakStages; // 54
		uint32_t healthFlags; // 58, 1 if it has health
		float health; // 5C
		uint8_t pad60[0xB4-0x60];
		uint32_t numMotions; // B4
		Motion *motions; // B8
		uint8_t padBC[0xE0-0xBC];
		int32_t arrivalMarker; // E0, id of the marker where a person comes to it
		int32_t occupiedMarker; // E4, and of the one where they are at a chair or a railing, less than 0 for the same. 0x651D20
		enum PointKind : uint32_t { AtMarker = 0, AtSegment = 1 }; // a marker by its id
		uint32_t isAttached; // E8, a byte. It is held by another section. 0x707560
		uint32_t attachedTo; // EC
		uint32_t hostPointKind; // F0, the point of the other section
		int32_t hostPoint; // F4
		uint32_t ownPointKind; // F8, the point of this one that lies on it
		int32_t ownPoint; // FC
		uint8_t pad100[0x110-0x100];
		uint32_t cameraBone; // 110, where the camera is while the player uses its screen. 0x6A1C50
		uint32_t fovBone; // 114, how far it is from the next one along x tells the field of view
		uint32_t fovOriginBone; // 118
		int32_t lookAtMarker; // 11C, id of the marker that the camera looks at. 0x6A1A50
		Use use; // 120, that of the object counts if there is none
		uint8_t pad148[0x164-0x148];
		Look *looks; // 164, for step 0x43
		uint32_t numLooks; // 168
		uint8_t pad16C[0x2EC-0x16C];
		uint8_t hasOwnHighlight; // 2EC, otherwise that of the object counts
		uint8_t isHighlighted; // 2ED
		uint16_t word2EE;
	};
	struct Command {
		enum Kind : uint32_t {
			EnterState = 1, StartTransition = 2, Signal = 3, LocalSignal = 4, SetFlag = 5,
			// of the DX3 object
			RunAction = 6, Output = 7, Trigger = 10
		};
		int32_t section; // 0
		uint32_t kind; // 4
		union {
			struct {
				uint32_t arg; // 8
				uint8_t value; // C
			};
			Action action; // 8
		};
	};
	struct Handler {
		uint32_t dword0; // 0
		uint32_t numCommands; // 4
		Command *commands; // 8
		uint32_t numQueries; // C
		Query **queries; // 10
	};
	// Something that is reported to the script of the object and to sequencer graphs
	struct Reaction {
		enum Kind : uint32_t { Entered = 1, Left = 2, TransitionStarted = 3, TransitionFinished = 4, FlagSet = 5 };
		uint32_t dword0; // 0
		uint32_t numQueries; // 4
		Query **queries; // 8
		int32_t section; // C, unless it's about a flag
		uint32_t kind; // 10
		int32_t subject; // 14, state, transition or (!) the section with the flag
		uint32_t bit; // 18
		uint8_t value; // 1C
		uint8_t gap1D[3];
		uint8_t once; // 20
		uint16_t objectId; // 22, zero for the object itself
	};
	struct Message { uint32_t id, handler; };

	uint16_t version; // 0
	uint16_t family; // 2
	uint16_t id; // 4
	uint16_t type; // 6
	uint32_t numSections; // 8
	SectionProp *sectionList; // C
	uint32_t numMessages; // 10
	Message *messages; // 14
	uint32_t numHandlers; // 18
	Handler *handlers; // 1C
	uint32_t numReactions; // 20
	Reaction *reactions; // 24
	uint32_t dword28; // 28
	uint32_t dword2C; // 2C
	uint32_t numQueries; // 30
	Query *queries; // 34, for scripts
	uint8_t pad38[0x74-0x38]; // of the DX3 object from here, others may be shorter
	uint32_t numSettings; // 74
	UberObjectSetting *settings; // 78, by id. The level can have others, see IntroDataUberObject
	uint8_t pad7C[0x84-0x7C];
	Use use; // 84
#ifdef ICARUS_NATIVE_RESOURCES
	Breaking breaking {}; // B4, retail's records are longer than this. See GetBreaking()
	const Breaking& GetBreaking() const { return breaking; }
#else
	const Breaking& GetBreaking() const { return *reinterpret_cast<const Breaking*>(reinterpret_cast<const char*>(this) + 0xB4); } // only objects of DX3 have it
#endif
};

struct TvShow{
	struct Dummy0 { uint32_t soundPlexDtp; };
	struct Dummy1 { uint32_t dword0; Dummy0 *ptr; };
	struct Dummy2 { Dummy1 *ptr; };

	uint32_t pad0[3];
	Dummy2 *ptr; // C
};

struct TvProgramEntry {
	uint32_t showDtpId;
	uint32_t dword4;
};

struct TvProgram {
	uint32_t one;
	uint32_t numEntries;
	TvProgramEntry *entries;
};

struct LootItem {
	uint32_t pickupDtpIndex; // 0
	uint32_t dword4;
	uint32_t dword8;
	uint32_t dwordC;
	uint32_t dword10;
	uint32_t dword14;
	uint32_t dword18;
	uint32_t dword1C;
	uint32_t dword20;
};

struct Loot {
	uint32_t sectionIndex;
	uint32_t numItems;
	LootItem *items;
};

struct EMail {
	uint16_t stridx_from;
	uint16_t stridx_to;
	uint16_t stridx_subject;
	uint16_t stridx_body;
	uint32_t dword8;
	uint32_t type; // C, for the movie
	uint32_t picture; // 10, of the sender. An EMailPicture, see DTPDataSection::getId
	uint8_t hasReaction; // 14, whether to run the script below each time it is read, 0x7E4FF8
	uint8_t pad15[3];
	uint32_t reaction; // 18, a smartscript, also see getId
	// TODO: 1C, number and ids of things the player learns from it, 0x66C190
};
static_assert(sizeof(EMail) == 0x1C);

struct EMailPicture {
	uint32_t dword0;
	uint32_t texture; // 4, section id
};

struct ScaleformScreen { // for example DTP 9598
	const char *path; // 0, without the extension
	uint8_t pad4[0x94-4];
	uint32_t movie; // 94, section id
};

struct Keycode {
	uint32_t localized;
	union {
		const char *code;
		struct {
			uint16_t stridx_username; // 4, of a computer
			uint16_t stridx_code; // 6
		};
	};
};

// Of an electronic newspaper
struct NewsImage {
	const char *name; // 0, by which the movie asks for it
	uint32_t texture; // 4, section id
};

struct NewsArticle {
	uint16_t stridx_headline; // 0
	uint16_t stridx_text; // 2
	uint8_t hasCondition; // 4
	uint8_t pad5[3];
	uint32_t conditionType; // 8
	void *condition; // C. TODO: not converted
	uint32_t dword10;
};

struct NewsMainArticle : NewsArticle {
	uint32_t numImages; // 14
	NewsImage *images; // 18
};

struct Newspaper { // for example DTP 7CE4
	uint16_t stridx_name; // 0
	uint16_t word2;
	NewsMainArticle *mainArticles; // 4
	uint32_t numMainArticles; // 8
	NewsArticle *secondaryArticles; // C
	uint32_t numSecondaryArticles; // 10
	uint32_t numAds; // 14
	NewsImage *ads; // 18
};

// The ireader_database record is 0x20 bytes on disk. Only the title and text are used.
// TODO: experience for the first reading (C) and a list of ids (10, 14), see 0x7F05F0
struct IReader {
	uint16_t stridx_author, stridx_title; // 0, 2. Few have an author, and the reader doesn't show it
	uint32_t number; // 4, 1 to 1D for those that give experience. All read is an achievement
	uint16_t stridx_text; // 8
};
static_assert(offsetof(IReader, stridx_title) == 2 && offsetof(IReader, stridx_text) == 8);
static_assert(sizeof(void*) != 4 || (sizeof(NewsArticle) == 0x14 && sizeof(NewsMainArticle) == 0x1C && sizeof(Newspaper) == 0x1C));

struct UberObjectLink {
	uint32_t output; // 0
	uint32_t target; // 4, unique id of an intro
	uint32_t event; // 8
};

// Changes a motion of the object
struct UberObjectMotionChange {
	uint32_t section, motion; // 0
	float from, to; // 8
	uint8_t hasSpeed; // 10
	float speed; // 14
	uint8_t hasAcceleration; // 18
	float acceleration; // 1C
};

struct IntroDataUberObject {
	enum LinkedElevator : uint8_t { IsElevator = 1, IsElevatorButton = 2 };

	uint32_t type; // 0
	uint8_t gap4[0x18-0x4];
	uint32_t *startEvents; // 18, that the object gets once, for example to lock it
	UberObjectSetting *settings; // 1C, only in types with links, like their number
	uint8_t gap20[4];
	uint8_t numStartEvents; // 24
	uint8_t numSettings; // 25
	uint8_t gap26[0x2C-0x26];
	uint8_t linkedElevator; // 2C, only in types with links
	uint8_t gap2D[3];
	// 30, two words. Ids of the lower and the upper door of an elevator, or for a button a byte that is
	// set if it calls the elevator down, and the id of the elevator
	uint32_t *elevatorIds;
	uint8_t gap34[4]; // a float, seconds of the lockout of a computer, see 0x7F1AB0
	uint8_t canBeHacked; // 38, only of computers
	uint8_t gap39[0x44-0x39];
	uint32_t numEMail; // 44
	uint32_t *email; // 48, email_database.drm must be loaded separately to retrieve
	uint32_t numConditionalEMail; // 4C
	void *conditionalEMail; // 50
	uint8_t gap54[4];
	uint8_t byte58; // 58, a bool for scripts, see uberobjectbase 15. Only in types with links
	uint8_t gap59[3];
	uint32_t keycode; // 5C
	uint32_t ireader; // 60, DTP id in ireader_database.drm
	Newspaper *newspaper; // 64
	UberObjectLink *links; // 68
	Loot *loot; // 6C
	uint8_t gap70[0x78-0x70];
	UberObjectMotionChange *motions; // 78
	uint8_t gap7C[0x88-0x7C];
	uint32_t *defaultPrograms; // 88
	uint8_t gap8C[0x90-0x8C];
	int32_t soundRoom; // 90, whose openness step 0x36 changes, or -1. Only in types with links, as the next one
	uint8_t gap94[0xC4-0x94];
	uint8_t cannotBeDamaged; // C4
	uint8_t gapC5[0xD8-0xC5];
	uint8_t numLinks; // D8
	uint8_t numLoot; // D9
	uint8_t gapDA[2];
	uint8_t numMotions; // DC
	uint8_t gapDD[3];
	uint8_t numDefaultPrograms; // E0

	bool HasLinks() const { return type == 0x11 || type == 0x41B; }
};

// Serialized with 4-byte pointers, converted if they are wider
static_assert(sizeof(void*) != 4 || (sizeof(UberObjectProp::SectionProp) == 0x2F0 &&
	sizeof(UberObjectProp::State) == 0x34 && sizeof(UberObjectProp::Transition) == 0x40 &&
	sizeof(UberObjectProp::Query) == 0x14 && sizeof(UberObjectProp::Handler) == 0x14 &&
	sizeof(UberObjectProp::Use) == 0x28 && sizeof(UberObjectProp) == 0xAC));
static_assert(sizeof(UberObjectProp::Condition) == 0x10 && sizeof(UberObjectProp::Action) == 0x3C &&
	sizeof(UberObjectProp::ConditionalAction) == 0x44 && sizeof(UberObjectProp::Command) == 0x44 &&
	sizeof(UberObjectProp::FlagCondition) == 8 && sizeof(UberObjectLink) == 0xC);
static_assert(sizeof(void*) != 4 || sizeof(UberObjectProp::Reaction) == 0x24);
static_assert(sizeof(void*) != 4 || (sizeof(UberObjectProp::BreakStage) == 0x34 && sizeof(UberObjectProp::BreakEffect) == 0x18 &&
	offsetof(UberObjectProp::SectionProp, healthFlags) == 0x58 && offsetof(IntroDataUberObject, soundRoom) == 0x90 &&
	offsetof(IntroDataUberObject, cannotBeDamaged) == 0xC4 && offsetof(IntroDataUberObject, numLinks) == 0xD8));
static_assert(sizeof(UberObjectProp::Motion) == 0x18 && sizeof(UberObjectMotionChange) == 0x20);
static_assert(sizeof(void*) != 4 || (offsetof(UberObjectProp::SectionProp, motions) == 0xB8 &&
	offsetof(UberObjectProp::SectionProp, attachedTo) == 0xEC &&
	offsetof(UberObjectProp::SectionProp, ownPoint) == 0xFC && offsetof(IntroDataUberObject, elevatorIds) == 0x30 &&
	offsetof(IntroDataUberObject, motions) == 0x78 && offsetof(IntroDataUberObject, numMotions) == 0xDC));
static_assert(sizeof(void*) != 4 || (offsetof(IntroDataUberObject, byte58) == 0x58 &&
	offsetof(IntroDataUberObject, startEvents) == 0x18 && offsetof(IntroDataUberObject, numStartEvents) == 0x24 &&
	offsetof(IntroDataUberObject, keycode) == 0x5C && offsetof(IntroDataUberObject, numDefaultPrograms) == 0xE0));

}
