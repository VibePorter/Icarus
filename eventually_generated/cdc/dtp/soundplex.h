#pragma once
#include <cstdint>

namespace dtp {

// The layouts here are the serialized ones on x86 only. Elsewhere cdcSound/SoundConvert.h fills them.
struct SoundPlex {
	enum SoundPlexSelector { // 137
		SoundPlexSelector_Silence = 0,
		SoundPlexSelector_Reference1 = 1,
		SoundPlexSelector_Reference2 = 2,
		SoundPlexSelector_Wave = 3,
		SoundPlexSelector_Stream = 4,
		SoundPlexSelector_Assignment = 5,
		SoundPlexSelector_Envelope = 6,
		SoundPlexSelector_Selector = 7,
		SoundPlexSelector_ChoiceList = 8,
		SoundPlexSelector_MaterialList = 9,
		SoundPlexSelector_Reaction = 10,
		SoundPlexSelector_Sequence = 11,
		SoundPlexSelector_Overlap = 12,
		SoundPlexSelector_Effect = 13,
		SoundPlexSelector_Oscillator = 14,
		SoundPlexSelector_Cinematic = 15,
		SoundPlexSelector_Stitching = 16
	};

	struct Assignment {
		SoundPlex *m_sound; // 0
		float m_delay; // 4, not applied yet
		float m_delayVariation; // 8
		float m_volume; // C
		float m_volumeVariation; // 10, up or down
		float m_pitch; // 14, semitones
		float m_pitchVariation; // 18
		float m_reverb; // 1C, see VoiceImpl::Update
		uint32_t dword20;
		float m_time; // 24, seconds until the end, not applied yet
		float m_timeVariation; // 28
		float m_distances[6]; // 2C, not applied yet
		uint32_t m_group; // 44, see SoundGroups
		uint8_t m_maxInstances; // 48, not applied yet
		uint8_t byte49; // how many there are, in retail
		uint16_t m_flags; // 4A. What is at 4C is used by retail at runtime
	};

	struct ChoiceList {
		uint32_t m_numSounds; // 0
		SoundPlex **m_sounds; // 4
		SoundPlex *m_soundData; // 8
		int8_t m_sequence; // C
		int8_t m_trackType; // D
		uint32_t m_counter; // 10
	};

	struct Selector { // one of several sounds, by what the condition asks for. It is followed by the choices
		struct Choice {
			uint32_t m_sound; // id
			const uint16_t *m_condition; // a surface, for materials
			uint32_t dword8;
		};

		uint32_t dword0;
		uint32_t dword4;
		uint32_t m_default; // 8, id
		uint32_t m_numChoices; // C

		const Choice *Choices() const { return reinterpret_cast<const Choice*>(this + 1); }
		uint32_t Find(uint16_t value) const {
			for (uint32_t i = 0; i < m_numChoices; i++)
				if (*Choices()[i].m_condition == value)
					return Choices()[i].m_sound;
			return m_default;
		}
	};

	struct Stitching { // goes over from one wave to another without a gap, see SoundPlexStitching.h
		struct Point {
			float m_time; // in the first wave, where the second may begin
			float m_window; // how long after that it still can be chosen
			uint32_t m_wave; // id of the second one
		};
		struct Part {
			uint32_t m_wave; // id
			float m_delay; // before it begins
			const Point *m_points;
			uint32_t m_numPoints;
		};
		const Part *m_parts;
		uint32_t m_numParts;
		uint8_t m_priority;
	};

	struct Stream { // compare with dtp::Multiplex
		const char *m_streamName;
		int8_t byte4; // TODO
		int8_t m_priorityStream;
		int8_t byte6;
		uint32_t dword8;
		uint32_t dwordC;
		int8_t byte10;
		int8_t byte11;
		uint16_t stringIndex12;
	};

	struct Wave {
		uint32_t m_id;
		// TODO
	};

	int32_t m_type;
	void *m_data;
};

static_assert(sizeof(void*) != 4 || (sizeof(SoundPlex) == 8 &&
	sizeof(SoundPlex::Selector) == 0x10 && sizeof(SoundPlex::Selector::Choice) == 0xC && sizeof(SoundPlex::ChoiceList) == 0x14 && sizeof(SoundPlex::Stream) == 0x14 &&
	sizeof(SoundPlex::Assignment) == 0x4C && sizeof(SoundPlex::Stitching) == 0xC && sizeof(SoundPlex::Stitching::Part) == 0x10));
static_assert(sizeof(SoundPlex::Stitching::Point) == 0xC);

}
