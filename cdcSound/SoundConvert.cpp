#include <new>
#include <unordered_set>
#include <vector>
#include "SoundConvert.h"
#include "cdcResource/SectionBlock.h"

namespace cdc {

using Plex = dtp::SoundPlex;

static constexpr uint32_t plexBytes = 8, choiceListBytes = 0x14, streamBytes = 0x14, selectorBytes = 0x10, selectorChoiceBytes = 0xC,
	assignmentBytes = 0x4C, stitchingBytes = 0xC, partBytes = 0x10, pointBytes = 0xC;
static constexpr uint32_t maxDepth = 256; // SoundPlexCollection::Create recurses as well

static float real(const SectionBlock& block, uint32_t offset) {
	const uint32_t bits = block.word(offset);
	float value;
	std::memcpy(&value, &bits, sizeof(value));
	return value;
}

struct NativeSounds::Node {
	Plex plex {};
	union {
		uint32_t word;
		float delay;
		Plex::Wave wave;
		Plex::Assignment assignment;
		Plex::Stream stream;
		Plex::ChoiceList choiceList;
		Plex::Stitching stitching;
	};
	std::vector<Plex*> children;
	std::vector<uint64_t> selector; // and its choices
	std::vector<uint16_t> conditions;
	std::vector<Plex::Stitching::Part> parts;
	std::vector<std::vector<Plex::Stitching::Point>> points; // of each part
	bool done = false;

	Node() : choiceList {} {}
};

static std::unordered_set<uintptr_t>& roots() {
	static std::unordered_set<uintptr_t> set;
	return set;
}

NativeSounds::NativeSounds() = default;
NativeSounds::~NativeSounds() = default;

bool NativeSounds::child(const SectionRecord& record, uintptr_t address, Plex *&result, uint32_t depth) {
	result = nullptr;
	if (address && !record.locate(address)) {
		if (!roots().count(address))
			return false; // belongs to an unrelated resource
		result = reinterpret_cast<Plex*>(address);
	} else if (address) {
		result = convert(record, address, depth);
		return result;
	}
	return true;
}

Plex *NativeSounds::convert(const SectionRecord& record, uintptr_t address, uint32_t depth) {
	auto& node = nodes[address];
	if (node)
		return node->done ? &node->plex : nullptr; // unfinished ones contain themselves
	node = std::make_unique<Node>();
	Node& target = *node; // the map may grow below
	target.done = depth < maxDepth && fill(record, address, target, depth);
	return target.done ? &target.plex : nullptr;
}

bool NativeSounds::fill(const SectionRecord& record, uintptr_t address, Node& node, uint32_t depth) {
	SectionBlock block, data;
	uintptr_t dataAt;
	if (!block.find(record, address, 1, plexBytes) || !block.pointer(4, dataAt))
		return false;
	Plex& plex = node.plex;
	plex.m_type = static_cast<int32_t>(block.raw(0));
	if (block.slot(0) || plex.m_type < 0)
		return false;

	auto field = [&](uint32_t offset, Plex *&result) {
		uintptr_t value;
		return data.pointer(offset, value) && child(record, value, result, depth + 1);
	};

	switch (plex.m_type) {
	case Plex::SoundPlexSelector_Wave:
		if (!dataAt)
			return true;
		// fall through
	case Plex::SoundPlexSelector_Silence:
	case Plex::SoundPlexSelector_Reference1:
	case Plex::SoundPlexSelector_Reference2:
		if (!data.find(record, dataAt, 1, 4))
			return false;
		node.word = data.word(0); // delay or id
		plex.m_data = &node.word;
		return true;

	case Plex::SoundPlexSelector_Assignment: {
		if (!data.find(record, dataAt, 1, assignmentBytes) || !field(0, node.assignment.m_sound))
			return false;
		Plex::Assignment& assignment = node.assignment;
		assignment.m_delay = real(data, 4);
		assignment.m_delayVariation = real(data, 8);
		assignment.m_volume = real(data, 0xC);
		assignment.m_volumeVariation = real(data, 0x10);
		assignment.m_pitch = real(data, 0x14);
		assignment.m_pitchVariation = real(data, 0x18);
		assignment.m_reverb = real(data, 0x1C);
		assignment.dword20 = data.word(0x20);
		assignment.m_time = real(data, 0x24);
		assignment.m_timeVariation = real(data, 0x28);
		for (uint32_t i = 0; i < 6; i++)
			assignment.m_distances[i] = real(data, 0x2C + i * 4);
		assignment.m_group = data.word(0x44);
		assignment.m_maxInstances = data.start[0x48];
		assignment.byte49 = data.start[0x49];
		assignment.m_flags = uint16_t(data.word(0x48) >> 16);
		plex.m_data = &assignment;
		return true;
	}

	case Plex::SoundPlexSelector_Envelope: // only its first pointer is known
		if (!data.find(record, dataAt, 1, 4) || !field(0, node.assignment.m_sound))
			return false;
		plex.m_data = &node.assignment;
		return true;

	case Plex::SoundPlexSelector_Stream: {
		if (!data.find(record, dataAt, 1, streamBytes))
			return false;
		Plex::Stream& stream = node.stream;
		if (!data.string(record, 0, stream.m_streamName))
			return false;
		stream.byte4 = data.start[4];
		stream.m_priorityStream = data.start[5];
		stream.byte6 = data.start[6];
		stream.dword8 = data.word(8);
		stream.dwordC = data.word(0xC);
		stream.byte10 = data.start[0x10];
		stream.byte11 = data.start[0x11];
		stream.stringIndex12 = static_cast<uint16_t>(data.raw(0x10) >> 16);
		plex.m_data = &stream;
		return true;
	}

	case Plex::SoundPlexSelector_Selector: {
		using Selector = Plex::Selector;
		if (!data.find(record, dataAt, 1, selectorBytes))
			return false;
		const uint32_t count = data.raw(0xC);
		SectionBlock choices;
		if (count && !choices.find(record, dataAt + selectorBytes, count, selectorChoiceBytes))
			return false;
		static_assert(sizeof(Selector) % alignof(Selector::Choice) == 0 && alignof(Selector::Choice) <= sizeof(uint64_t));
		node.selector.resize((sizeof(Selector) + count * sizeof(Selector::Choice) + 7) / 8);
		node.conditions.resize(count);
		auto *selector = new (node.selector.data()) Selector {data.word(0), data.word(4), data.word(8), count};
		for (uint32_t i = 0; i < count; i++) {
			const uint32_t at = i * selectorChoiceBytes;
			uintptr_t condition;
			SectionBlock value;
			if (!choices.pointer(at + 4, condition) || !value.find(record, condition, 1, 2, 2))
				return false;
			std::memcpy(&node.conditions[i], value.start, 2);
			new (reinterpret_cast<Selector::Choice*>(selector + 1) + i) Selector::Choice {choices.word(at), &node.conditions[i], choices.word(at + 8)};
		}
		plex.m_data = selector;
		return true;
	}

	case Plex::SoundPlexSelector_ChoiceList: {
		if (!data.find(record, dataAt, 1, choiceListBytes))
			return false;
		Plex::ChoiceList& list = node.choiceList;
		list.m_numSounds = data.raw(0);
		list.m_soundData = nullptr; // the nodes behind m_sounds, but not contiguous here
		list.m_sequence = data.start[0xC];
		list.m_trackType = data.start[0xD];
		list.m_counter = data.raw(0x10);
		uintptr_t table;
		if (!data.pointer(4, table) || (list.m_numSounds > 1 && list.m_counter >= list.m_numSounds))
			return false;
		if (list.m_numSounds) {
			const uint32_t count = list.m_numSounds;
			if (!data.find(record, table, count, 4))
				return false;
			node.children.resize(count);
			for (uint32_t i = 0; i < count; i++)
				if (!field(i * 4, node.children[i]))
					return false;
			list.m_sounds = node.children.data();
		}
		plex.m_data = &list;
		return true;
	}

	case Plex::SoundPlexSelector_Stitching: {
		if (!data.find(record, dataAt, 1, stitchingBytes))
			return false;
		const uint32_t count = data.raw(4);
		uintptr_t partsAt;
		SectionBlock parts;
		if (!data.pointer(0, partsAt) || (count && !parts.find(record, partsAt, count, partBytes)))
			return false;
		node.parts.resize(count);
		node.points.resize(count);
		for (uint32_t i = 0; i < count; i++) {
			const uint32_t at = i * partBytes, numPoints = parts.raw(at + 0xC);
			uintptr_t pointsAt;
			SectionBlock points;
			if (!parts.pointer(at + 8, pointsAt) || (numPoints && !points.find(record, pointsAt, numPoints, pointBytes)))
				return false;
			for (uint32_t j = 0; j < numPoints; j++)
				node.points[i].push_back({real(points, j * pointBytes), real(points, j * pointBytes + 4), points.word(j * pointBytes + 8)});
			node.parts[i] = {parts.word(at), real(parts, at + 4), node.points[i].data(), numPoints};
		}
		node.stitching = {node.parts.data(), count, static_cast<uint8_t>(data.start[8])};
		plex.m_data = &node.stitching;
		return true;
	}
	}
	plex.m_data = reinterpret_cast<void*>(dataAt); // unknown layout, still serialized
	return true;
}

NativeSoundRoot::NativeSoundRoot() { roots().insert(reinterpret_cast<uintptr_t>(&root)); }
NativeSoundRoot::~NativeSoundRoot() { roots().erase(reinterpret_cast<uintptr_t>(&root)); }

bool NativeSoundRoot::convert(const SectionRecord& record, uintptr_t address) {
	Plex *plex;
	if (!address || !sounds.convert(record, address, plex))
		return false;
	root = *plex;
	return true;
}

}
