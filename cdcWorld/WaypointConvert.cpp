#include <cstring>
#include "WaypointConvert.h"
#include "IntroExtraDataConvert.h"
#include "cdcResource/SectionBlock.h"

namespace cdc {
namespace {

constexpr uint32_t setBytes = 0x60, nodeBytes = 0x50;

struct Converter {
	const SectionRecord& record;
	NativeWaypoints& native;

	static float real(const SectionBlock& block, uint32_t offset) {
		const uint32_t word = block.word(offset);
		float value;
		std::memcpy(&value, &word, 4);
		return value;
	}

	bool data(const SectionBlock& from, dtp::WaypointNode& out) {
		using Node = dtp::WaypointNode;
		uintptr_t address, at;
		SectionBlock block, point;
		if (out.kind != Node::Wait && out.kind != Node::LookAt && out.kind != Node::LookForever && out.kind != Node::Here && out.kind != Node::AtAnchor)
			return true;
		if (!from.pointer(0x44, address))
			return false;
		if (!address) // they pass through
			return true;
		switch (out.kind) {
		case Node::Wait:
			if (!block.find(record, address, 1, 0xC))
				return false;
			out.wait = &native.waits.emplace_back(dtp::WaypointWait {block.word(0), real(block, 4), real(block, 8)});
			return true;
		case Node::LookAt: case Node::LookForever: {
			const bool hasTimes = out.kind == Node::LookAt;
			if (!block.find(record, address, 1, hasTimes ? 0x10 : 8) || !block.pointer(4, at))
				return false;
			dtp::WaypointLook look {block.word(0), nullptr, hasTimes ? real(block, 8) : 0.f, hasTimes ? real(block, 12) : 0.f};
			if (at) {
				if (!point.find(record, at, 1, 0x40))
					return false;
				auto& to = native.points.emplace_back();
				for (uint32_t i = 0; i < 3; i++)
					to.position[i] = real(point, 0x30 + i * 4);
				look.point = &to;
			}
			out.look = &native.looks.emplace_back(look);
			return true;
		}
		default:
			auto& place = native.occupations.emplace_back();
			if (out.kind == Node::AtAnchor) {
				if (!block.find(record, address, 1, 0x18))
					return false;
				place.anchor = block.word(0);
				place.section = block.word(4);
				address += 8;
			}
			if (!convertOccupations(record, address, place.list, native.entries.emplace_back()))
				return false;
			if (out.kind == Node::AtAnchor)
				out.atAnchor = &place;
			else
				out.here = &place.list;
			return true;
		}
	}

	bool set(const SectionBlock& from, dtp::WaypointSet& out) {
		uintptr_t address;
		SectionBlock block;
		for (uint32_t i = 0; i < 16; i++)
			out.matrix[i / 4][i % 4] = real(from, i * 4);
		out.numNodes = from.word(0x50);
		out.mode = from.word(0x58);
		if (!from.pointer(0x54, address) || (out.numNodes && !block.find(record, address, out.numNodes, nodeBytes)))
			return false;
		auto& nodes = native.nodes.emplace_back(out.numNodes);
		for (uint32_t i = 0; i < out.numNodes; i++) {
			auto& node = nodes[i];
			if (!block.find(record, address + i * nodeBytes, 1, nodeBytes))
				return false;
			for (uint32_t k = 0; k < 12; k++)
				node.axes[k / 4][k % 4] = real(block, k * 4);
			for (uint32_t k = 0; k < 4; k++)
				node.position[k] = real(block, 0x30 + k * 4);
			node.unknown40 = int8_t(block.start[0x40]);
			node.kind = uint8_t(block.start[0x41]);
			node.movement = block.word(0x4C);
			if (!data(block, node))
				return false;
		}
		out.nodes = nodes.data();
		return true;
	}
};

}

const dtp::WaypointSet *NativeWaypoints::At(uintptr_t address) const {
	if (address < source || (address - source) % setBytes || (address - source) / setBytes >= sets.size())
		return nullptr;
	return &sets[(address - source) / setBytes];
}

bool convertWaypoints(const SectionRecord& record, uintptr_t address, uint32_t count, NativeWaypoints& out) {
	out.source = address;
	if (!count)
		return true;
	SectionBlock block;
	bool good = address && block.find(record, address, count, setBytes);
	if (good)
		out.sets.resize(count);
	for (uint32_t i = 0; good && i < count; i++)
		good = block.find(record, address + i * setBytes, 1, setBytes) && Converter {record, out}.set(block, out.sets[i]);
	if (!good)
		out = {};
	return good;
}

}
