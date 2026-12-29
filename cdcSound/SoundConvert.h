#pragma once
#include <cstdint>
#include <memory>
#include <unordered_map>
#include "cdc/dtp/soundplex.h"

namespace cdc {

struct SectionRecord;

// Sound trees with native pointers. Stream names and the data of unknown node types stay
// in the payloads, which must outlive this. Conversion writes to neither.
class NativeSounds {
	struct Node;
	std::unordered_map<uintptr_t, std::unique_ptr<Node>> nodes; // by serialized address
	bool fill(const SectionRecord& record, uintptr_t address, Node& node, uint32_t depth);
	dtp::SoundPlex *convert(const SectionRecord& record, uintptr_t address, uint32_t depth);
	bool child(const SectionRecord& record, uintptr_t address, dtp::SoundPlex *&result, uint32_t depth);
public:
	NativeSounds();
	~NativeSounds();
	NativeSounds(const NativeSounds&) = delete;
	NativeSounds& operator=(const NativeSounds&) = delete;

	// Converts what a pointer field holds: null, a serialized node, or a NativeSoundRoot.
	// Repeated addresses give the same node. Returns false if a node leaves its section or
	// contains itself. This object must not be used any more then.
	bool convert(const SectionRecord& record, uintptr_t address, dtp::SoundPlex *&result) {
		return child(record, address, result, 0);
	}
};

// A tree that is a resource by itself. Its address is known before conversion, because
// other sections may already refer to it.
class NativeSoundRoot {
	NativeSounds sounds;
	dtp::SoundPlex root {};
public:
	NativeSoundRoot();
	~NativeSoundRoot();
	NativeSoundRoot(const NativeSoundRoot&) = delete;
	NativeSoundRoot& operator=(const NativeSoundRoot&) = delete;

	dtp::SoundPlex *get() { return &root; }
	bool convert(const SectionRecord& record, uintptr_t address);
};

}
