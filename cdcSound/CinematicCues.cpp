#include "CinematicCues.h"
#include <algorithm>
#include <cstring>
#include "cdcResource/GraphReader.h"

namespace cdc {

// A value of the kind that scripts call "smart" has a symbol, its type, its kind and a pointer to the rest
// (0x7D3EE0). A call names a resource with another value at 0x1C, which is a call as well, or in the end the
// native script that does the work. Each call can add arguments and say which object it is for.
static bool readCall(const GraphReader& reader, uintptr_t address, CinematicCue& cue, uint32_t depth = 0) {
	enum : uint8_t { Call = 1, Native = 2, Symbol = 8, Variable = 9 };
	enum : uint16_t { Target = 0xDE8, Position = 0x7EE, Rotation = 0x56B };
	const auto open = [&](uintptr_t address, SharedBlock& value, uintptr_t& data, uint8_t& kind) {
		if (!reader.open(value, address, 1, 8))
			return false;
		kind = value.start[3];
		return value.follow(4, data) && data;
	};
	SharedBlock value, block;
	uintptr_t data, more;
	uint8_t kind;
	if (depth > 4 || !open(address, value, data, kind))
		return false;
	if (kind == Native) {
		if (!reader.open(block, data, 1, 4))
			return false;
		cue.script = block.raw(0);
		return true;
	}
	if (kind != Call || !reader.open(block, data, 1, 16) || !block.follow(4, more))
		return false;
	if (more && !cue.object) {
		SharedBlock variable, id;
		if (!open(more, value, data, kind))
			return false;
		uint16_t symbol;
		std::memcpy(&symbol, value.start, 2);
		if (symbol == Target && kind == Variable) {
			if (!reader.open(variable, data, 1, 8) || !variable.follow(4, more) || !reader.open(id, more, 1, 4))
				return false;
			cue.object = id.raw(0);
		}
	}
	if (!reader.list(block, 12, block.raw(8), 12, [&](const SharedBlock& argument, uint32_t at) {
			uintptr_t address;
			uint32_t symbol;
			uint16_t name;
			std::memcpy(&name, argument.start + at, 2);
			if (argument.start[at + 3] == Call && (name == Position || name == Rotation)) {
				uint32_t& script = name == Position ? cue.position : cue.rotation;
				CinematicCue inner;
				if (script) // of an outer call, which goes first
					return true;
				// Another object than that of the call is not in any file
				if (!readCall(reader, reinterpret_cast<uintptr_t>(argument.start) + at, inner, depth + 1) || inner.object)
					return false;
				script = inner.script;
				if (name == Position)
					cue.positionFrom = inner.position;
				return true;
			}
			if (argument.start[at + 3] != Symbol)
				return true;
			if (!argument.follow(at + 4, address) || !reader.symbol(address, symbol))
				return false;
			cue.function = uint16_t(symbol);
			return true;
		}))
		return false;
	if (!block.follow(0, more) || !more)
		return false;
	const GraphReader called {reader.record, more, 0x10000}; // its size is only known to the record
	return readCall(called, more + 0x1C, cue, depth + 1);
}

bool CINEMATIC_ReadCall(const SectionRecord& record, uintptr_t address, CinematicCue& call) {
	constexpr uintptr_t before = 0x7FFFFFFF; // only the record limits it
	return readCall({record, address > before ? address - before : 0, UINT32_MAX}, address, call);
}

// Two floats and two words, and then rows until the kind 0xFFFF. A row has the kind, the frame, the id of
// an instance, a bone of it, and as many words as the upper four bits of the kind say.
bool CinematicCues::Read(const SectionRecord& record, uintptr_t address, uint32_t size) { // 0x604D70
	enum : uint16_t { End = 0xFFFF, What = 3, Sound = 0, Effect = 1, Off = 4, Variant = 0xC00 };
	const GraphReader reader {record, address, size};
	cues.clear();
	next = 0;
	others = 0;
	for (uint32_t at = 0x10;;) {
		SharedBlock row;
		uint16_t kind, frame;
		if (!reader.open(row, address + at, 1, 4))
			return false;
		std::memcpy(&kind, row.start, 2);
		std::memcpy(&frame, row.start + 2, 2);
		if (kind == End)
			break;
		const uint32_t bytes = 12 + (kind >> 12) * 4;
		if (!reader.open(row, address + at, 1, bytes))
			return false;
		at += bytes;
		if (kind & (Off | Variant)) // retail leaves them out as well
			continue;
		if ((kind & What) != Sound) {
			CinematicCue cue {frame};
			uintptr_t call;
			if ((kind & What) == Effect && bytes >= 20 && uint16_t(row.raw(12)) == 0x48 && // 0x7741D0
				row.follow(16, call) && readCall(reader, call, cue))
				cue.actor = row.raw(4), cues.push_back(cue);
			else
				others++;
			continue;
		}
		CinematicCue cue {frame, row.raw(4), false, nullptr};
		uintptr_t sound;
		SharedBlock plex;
		if (bytes < 20 || !row.follow(16, sound))
			return false;
		cue.isInPlace = row.start[13] != 0;
		if (!sound)
			continue;
		if (!reader.open(plex, sound, 1, 8))
			return false;
		if (!record.nativeStorage())
			cue.sound = reinterpret_cast<dtp::SoundPlex*>(sound);
		else if (!sounds.convert(record, sound, cue.sound))
			return false;
		cues.push_back(cue);
	}
	std::stable_sort(cues.begin(), cues.end(), [](auto& a, auto& b) { return a.frame < b.frame; });
	return true;
}

}
