#include <cmath>
#include "CharacterData.h"
#include "SectionBlock.h"

namespace cdc {

bool readFace(const SectionRecord& record, uintptr_t base, FaceActor& out) { // 0x468480
	out = {};
	SharedBlock block, header, archive;
	uintptr_t at, data;
	if (!block.open(record, base, 1, 0xBC) || !block.follow(0xB8, at))
		return false;
	if (!at)
		return true;
	if (!header.open(record, at, 1, 0x10) || !header.follow(4, data))
		return false;
	const uint32_t size = header.raw(8);
	if (!data || !size)
		return true;
	if (!archive.open(record, data, size, 1, 1) || !out.Parse(archive.start, size))
		return false;
	out.firstSegment = header.raw(0xC) & 0xFFFF;
	return true;
}

bool readSex(const SectionRecord& record, uintptr_t tuneData) {
	SharedBlock head;
	return head.open(record, tuneData, 1, 0x18) && head.raw(0) >> 16 == 0x53 && (head.raw(4) & 0xFFFF) == 0xB00B && head.raw(0x14) == 1;
}

bool readHealth(const SectionRecord& record, uintptr_t base, uintptr_t tuneData, HealthData& out) { // 0x666560
	out = {};
	SharedBlock head, block, object, table;
	if (!head.open(record, tuneData, 1, 8) || (head.raw(4) & 0xFFFF) != 0xB00B)
		return true;
	if (const uint32_t family = head.raw(0) >> 16; family != 0x53 && family != 3)
		return true;
	constexpr uint32_t at = 0x2A0;
	if (!block.open(record, tuneData, 1, at + 0xBC))
		return false;
	auto real = [&](uint32_t offset) {
		float value;
		std::memcpy(&value, block.start + at + offset, 4);
		return value;
	};
	auto low = [&](uint32_t offset) { return block.raw(at + offset) & 0xFFFF; };
	HealthData data;
	data.toughWhenLow = block.raw(at) & 1;
	data.regenerates = block.raw(at) & 2;
	data.invulnerable = block.raw(at + 4) & 1;
	data.immortal = block.raw(at + 4) & 2;
	data.max = real(8);
	data.lowPercent = float(low(0xC));
	data.maxExtra = real(0x14);
	data.toughPercent = float(low(0x20));
	data.toughReduction = float(block.raw(at + 0x20) >> 16);
	data.numTough = low(0x24);
	data.regenDelay = real(0x68);
	data.regenTime = real(0x6C);
	data.fallMin = real(0x70);
	data.fallLethal = real(0x74);
	data.numFall = low(0x78);
	if (!std::isfinite(data.max) || data.max < 0.f || data.numTough > HealthData::curvePoints || data.numFall > HealthData::curvePoints)
		return false;
	std::memcpy(data.tough.data(), block.start + at + 0x28, sizeof(data.tough));
	std::memcpy(data.fall.data(), block.start + at + 0x7C, sizeof(data.fall));
	uintptr_t resistances;
	if (!object.open(record, base, 1, 0x30) || !object.follow(0x2C, resistances))
		return false;
	if (resistances) {
		if (!table.open(record, resistances, HealthData::numResistances, 4))
			return false;
		std::memcpy(data.resistances.data(), table.start, sizeof(data.resistances));
	}
	out = data;
	return true;
}

bool readBodyParts(const SectionRecord& record, uintptr_t base, uintptr_t tuneData, BodyParts& out) { // 0x6661A0
	out = {};
	SharedBlock head, tune, object, parts, ranges, factors;
	if (!head.open(record, tuneData, 1, 8) || (head.raw(4) & 0xFFFF) != 0xB00B || head.raw(0) >> 16 != 0x53)
		return true;
	constexpr uint32_t limit = 256; // people have 16 parts
	uintptr_t partsAt, factorsAt;
	if (!tune.open(record, tuneData, 1, 0x4F4) || !object.open(record, base, 1, 0xA8) ||
		!object.follow(0xA4, partsAt) || !tune.follow(0x4E0, factorsAt))
		return false;
	BodyParts data;
	const uint32_t numParts = object.raw(0xA0), numFactors = tune.raw(0x4DC);
	if (numParts > limit || numFactors > limit || (numParts && !parts.open(record, partsAt, numParts, 0xC)) ||
		(numFactors && !factors.open(record, factorsAt, numFactors, sizeof(BodyPartFactor))))
		return false;
	for (uint32_t i = 0; i < numParts; i++) {
		const uint32_t numRanges = parts.raw(i * 0xC + 4);
		uintptr_t rangesAt;
		if (numRanges > limit || !parts.follow(i * 0xC + 8, rangesAt) || (numRanges && !ranges.open(record, rangesAt, numRanges, 8)))
			return false;
		for (uint32_t j = 0; j < numRanges; j++) {
			const uint32_t segments = ranges.raw(j * 8 + 4);
			data.ranges.push_back({uint16_t(parts.raw(i * 0xC)), int16_t(segments), int16_t(segments >> 16)});
		}
	}
	auto real = [](const SharedBlock& block, uint32_t offset) {
		float value;
		std::memcpy(&value, block.start + offset, 4);
		return value;
	};
	for (uint32_t i = 0; i < numFactors; i++)
		data.factors.push_back({uint16_t(factors.raw(i * 8)), 0, real(factors, i * 8 + 4)});
	// TODO: a person who wears the look of another object (family 5D) has the headgear of that. 0x656630
	data.headgear = uint8_t(tune.raw(0x5C));
	data.headgear4 = {tune.raw(0x4E4) != 0, real(tune, 0x4E8)};
	data.headgear2 = {tune.raw(0x4EC) != 0, real(tune, 0x4F0)};
	out = std::move(data);
	return true;
}

bool readSight(const SectionRecord& record, uintptr_t tuneData, SightData& out) { // 0x63A480
	out = {};
	SharedBlock head, block;
	if (!head.open(record, tuneData, 1, 8) || (head.raw(4) & 0xFFFF) != 0xB00B || head.raw(0) >> 16 != 0x53)
		return true;
	constexpr uint32_t at = 0x6F0, shapes = at + 0x1C;
	SightShape read[3];
	if (!block.open(record, tuneData, 1, shapes + sizeof(read)))
		return false;
	std::memcpy(read, block.start + shapes, sizeof(read));
	for (const SightShape& shape : read)
		for (float value : {shape.range, shape.nearWidth, shape.nearUp, shape.nearDown, shape.farWidth, shape.farUp, shape.farDown})
			if (!std::isfinite(value))
				return false;
	out = {int16_t(block.raw(at + 4)), read[0], read[1], read[2]};
	return true;
}

bool readSteps(const SectionRecord& record, uintptr_t tuneData, StepNoise& out) { // 0x781E50
	out = {};
	SharedBlock head, block;
	if (!head.open(record, tuneData, 1, 8) || (head.raw(4) & 0xFFFF) != 0xB00B || head.raw(0) >> 16 != 3)
		return true;
	constexpr uint32_t speed = 0x78, curve = 0x208, radius = 0x228;
	if (!block.open(record, tuneData, 1, radius + 4))
		return false;
	StepNoise read;
	std::memcpy(read.curve, block.start + curve, sizeof(read.curve));
	std::memcpy(&read.speed, block.start + speed, 4);
	std::memcpy(&read.radius, block.start + radius, 4);
	if (!std::isfinite(read.speed) || !std::isfinite(read.radius) || read.radius < 0.f)
		return false;
	out = read;
	return true;
}

bool readRagdollRig(const SectionRecord& record, uintptr_t tuneData, RagdollRig& out) { // 0x4722A0, 0x511910, 0x5112A0
	out = {};
	SharedBlock head;
	if (!head.open(record, tuneData, 1, 8) || head.raw(0) >> 16 != 0x53 || (head.raw(4) & 0xFFFF) != 0xB00B)
		return true;
	const auto location = record.locate(tuneData);
	if (!location) return true; // an external x86 resource cannot be checked here
	const auto *entry = location->record->get(location->section);
	const uintptr_t resource = reinterpret_cast<uintptr_t>(entry ? entry->base() : nullptr);
	if (!resource || entry->size < 0x64) return true;
	SharedBlock root, variants, bodies, tune;
	if (!root.open(*location->record, resource, 1, 0x64)) return false;
	const uint32_t count = root.raw(0x5C);
	if (!count) return true;
	uintptr_t table;
	if (count > 16 || !root.follow(0x60, table) || !table || !variants.open(*location->record, table, count, 0x5C))
		return false;
	RagdollRig read;
	if (!tune.open(*location->record, tuneData, 1, 0x3C8)) return false;
	for (uint32_t i = 0; i < read.choices.size(); ++i)
		read.choices[i] = tune.raw(0x3A4 + i * 4);
	read.variants.reserve(count);
	for (uint32_t variant = 0; variant < count; ++variant) {
		const uint32_t at = variant * 0x5C;
		const uint32_t numBodies = variants.raw(at + 0x38);
		uintptr_t data;
		if (numBodies > 24 || !variants.follow(at + 0x34, data) ||
			(numBodies && (!data || !bodies.open(*location->record, data, numBodies, 0x84))))
			return false;
		RagdollVariant selected;
		std::memcpy(&selected.massScale, variants.start + at + 4, 4);
		std::memcpy(&selected.radiusScale, variants.start + at + 0xC, 4);
		std::memcpy(&selected.inertiaScale, variants.start + at + 0x2C, 4);
		std::memcpy(&selected.angularDamping, variants.start + at + 0x20, 4);
		std::memcpy(&selected.linearDamping, variants.start + at + 0x24, 4);
		for (const auto& [value, offset] : {std::pair{&selected.frictionScale, 0x40u}, {&selected.sleepAngularSpeed, 0x14u},
			{&selected.sleepLinearSpeed, 0x18u}, {&selected.jointForceScale, 0x3Cu}, {&selected.angularSoftness, 0x44u},
			{&selected.linearSoftness, 0x48u}, {&selected.warmStart, 0x4Cu}}) {
			std::memcpy(value, variants.start + at + offset, 4);
			if (!std::isfinite(*value)) return false;
		}
		selected.sleeps = variants.start[at + 0x10] != 0;
		selected.passes = uint8_t(variants.start[at + 0x28]);
		selected.bodiesPlaceBones = variants.start[at + 0x30] != 0;
		if (!std::isfinite(selected.massScale) || !std::isfinite(selected.radiusScale) ||
		    !std::isfinite(selected.inertiaScale) || !std::isfinite(selected.angularDamping) ||
		    !std::isfinite(selected.linearDamping)) return false;
		selected.bodies.reserve(numBodies);
		for (uint32_t i = 0; i < numBodies; ++i) {
			const uint32_t boneAt = i * 0x84;
			const auto shortAt = [&](uint32_t offset) { int16_t v; std::memcpy(&v, bodies.start + boneAt + offset, 2); return v; };
			const int16_t bone = shortAt(4), start = shortAt(6), end = shortAt(0x14);
			const int32_t parent = static_cast<int32_t>(bodies.raw(boneAt + 0x24));
			RagdollBody body;
			if (bone < 0 || bone >= 512 || start >= 512 || end >= 512 || parent < -1 || parent >= int32_t(i))
				return false;
			body.bone = uint16_t(bone);
			body.startBone = uint16_t(start >= 0 ? start : bone);
			body.endBone = uint16_t(end >= 0 ? end : bone);
			body.parent = parent;
			std::memcpy(&body.startOffset, bodies.start + boneAt + 8, 12);
			std::memcpy(&body.endOffset, bodies.start + boneAt + 0x18, 12);
			std::memcpy(&body.mass, bodies.start + boneAt + 0x28, 4);
			std::memcpy(&body.radius, bodies.start + boneAt + 0x2C, 4);
			body.box = uint8_t(bodies.start[boneAt + 0x30]);
			std::memcpy(&body.secondRadius, bodies.start + boneAt + 0x34, 4);
			std::memcpy(&body.bodyParameter38, bodies.start + boneAt + 0x38, 4);
			std::memcpy(&body.bodyParameter3C, bodies.start + boneAt + 0x3C, 4);
			body.joint = bodies.raw(boneAt + 0x40);
			std::memcpy(&body.jointOffset, bodies.start + boneAt + 0x44, 12);
			std::memcpy(&body.jointAxisA, bodies.start + boneAt + 0x50, 12);
			std::memcpy(&body.jointAxisB, bodies.start + boneAt + 0x5C, 12);
			std::memcpy(body.angles.data(), bodies.start + boneAt + 0x68, 5 * 4);
			std::memcpy(&body.jointAxisParameter, bodies.start + boneAt + 0x7C, 4);
			body.flags80 = bodies.raw(boneAt + 0x80);
			if (body.joint > 4) return false;
			for (float value : {body.startOffset.x, body.startOffset.y, body.startOffset.z,
			                    body.endOffset.x, body.endOffset.y, body.endOffset.z,
			                    body.jointOffset.x, body.jointOffset.y, body.jointOffset.z,
			                    body.jointAxisA.x, body.jointAxisA.y, body.jointAxisA.z,
			                    body.jointAxisB.x, body.jointAxisB.y, body.jointAxisB.z,
			                    body.mass, body.radius, body.secondRadius, body.bodyParameter38, body.bodyParameter3C,
			                    body.jointAxisParameter,
			                    body.angles[0], body.angles[1], body.angles[2], body.angles[3], body.angles[4]})
				if (!std::isfinite(value)) return false;
			selected.bodies.push_back(body);
		}
		read.variants.push_back(std::move(selected));
	}
	out = std::move(read);
	return true;
}

namespace {

struct BarkReader {
	const SectionRecord& record;
	BarkTable& out;
	std::optional<SectionRecord::Location> last;

	static constexpr uint32_t maxNodes = 0x10000, maxDepth = 16;

	// Most of a table is in one section, so try that first: there are thousands of blocks
	bool open(SharedBlock& block, uintptr_t address, uint32_t count, uint32_t stride) {
		if (last) {
			const auto start = reinterpret_cast<uintptr_t>(last->record->get(last->section)->base());
			const uint32_t size = last->offset + last->remaining;
			if (address >= start && address - start < size) {
				const auto offset = static_cast<uint32_t>(address - start);
				block.at = SectionRecord::Location {last->record, last->section, offset, size - offset};
				block.start = reinterpret_cast<const char*>(address);
				return address % 4 == 0 && count <= block.at->remaining / stride;
			}
		}
		const bool opened = block.open(record, address, count, stride);
		if (block.at)
			last = block.at;
		return opened;
	}
	static uint32_t id(const SharedBlock& block, uint32_t offset) {
		const auto *slot = block.at ? block.slot(offset) : nullptr;
		return slot && slot->kind == 2 ? slot->resolved && slot->value < UINT32_MAX ? static_cast<uint32_t>(slot->value) : 0 : block.raw(offset);
	}
	static float real(const SharedBlock& block, uint32_t offset) {
		float value;
		std::memcpy(&value, block.start + offset, 4);
		return value;
	}

	bool node(uint32_t index, int8_t type, uintptr_t address, uint32_t depth) {
		BarkTable::Node node;
		node.type = type;
		if (type < BarkTable::Node::Group || type > BarkTable::Node::Single || !address) {
			node.type = -1;
			out.nodes[index] = node;
			return true;
		}
		SharedBlock block;
		uintptr_t list;
		if (type == BarkTable::Node::Group) {
			SharedBlock children;
			if (depth >= maxDepth || !open(block, address, 1, 8) || !block.follow(0, list))
				return false;
			std::memcpy(&node.voice, block.start + 4, 2);
			node.city = block.start[6];
			node.numChildren = static_cast<uint8_t>(block.start[7]);
			node.firstChild = static_cast<uint32_t>(out.nodes.size());
			if (node.numChildren && !open(children, list, node.numChildren, 8))
				return false;
			if (out.nodes.size() + node.numChildren > maxNodes)
				return false;
			out.nodes.resize(out.nodes.size() + node.numChildren);
			out.nodes[index] = node;
			for (uint32_t i = 0; i < node.numChildren; i++) {
				uintptr_t child;
				if (!children.follow(i * 8 + 4, child) || !this->node(node.firstChild + i, children.start[i * 8], child, depth + 1))
					return false;
			}
			return true;
		}
		const bool isList = type == BarkTable::Node::List;
		if (!open(block, address, 1, isList ? 0x20 : 0x1C) || !block.follow(0xC, list))
			return false;
		node.interval = real(block, 4);
		node.weight = block.start[0x15];
		node.numConditions = static_cast<uint8_t>(block.start[0x16]);
		node.firstCondition = static_cast<uint32_t>(out.conditions.size());
		SharedBlock conditions, sounds;
		if (node.numConditions && !open(conditions, list, node.numConditions, 12))
			return false;
		for (uint32_t i = 0; i < node.numConditions; i++)
			out.conditions.push_back({conditions.raw(i * 12), conditions.raw(i * 12 + 4)});
		node.firstSound = static_cast<uint32_t>(out.sounds.size());
		node.numSounds = 1;
		if (isList) {
			node.numSounds = static_cast<uint8_t>(block.start[0x18]);
			if (!block.follow(0x1C, list) || (node.numSounds && !open(sounds, list, node.numSounds, 4)))
				return false;
		}
		for (uint32_t i = 0; i < node.numSounds; i++)
			out.sounds.push_back(isList ? id(sounds, i * 4) : id(block, 0x18));
		out.nodes[index] = node;
		return true;
	}

	bool read(uintptr_t tuneData) {
		SharedBlock head, table;
		// Other objects have other data there, which may be shorter
		if (!open(head, tuneData, 1, 8) || head.raw(0) >> 16 != 0x53 || (head.raw(4) & 0xFFFF) != 0xB00B)
			return true;
		uintptr_t shared, list;
		if (!open(head, tuneData, 1, 0x470) || !head.follow(0x464, shared))
			return false;
		uint32_t count = head.raw(0x468);
		if (shared) {
			SharedBlock other;
			if (!open(other, shared, 1, 8) || !other.follow(4, list))
				return false;
			count = other.raw(0);
		} else if (!head.follow(0x46C, list)) {
			return false;
		}
		if (count > 0x1000 || (count && !open(table, list, count, 0x20)))
			return false;
		for (uint32_t i = 0; i < count; i++) {
			const uint32_t at = i * 0x20;
			uintptr_t root;
			if (!table.follow(at + 0x1C, root) || out.nodes.size() >= maxNodes)
				return false;
			const auto index = static_cast<uint32_t>(out.nodes.size());
			out.nodes.emplace_back();
			out.barks.push_back({table.raw(at), real(table, at + 4), real(table, at + 8),
				static_cast<int8_t>(table.start[at + 0x14]), static_cast<int8_t>(table.start[at + 0x15]), index});
			if (!node(index, table.start[at + 0x18], root, 0))
				return false;
		}
		return true;
	}
};

}

bool readBarks(const SectionRecord& record, uintptr_t tuneData, BarkTable& out) {
	out = {};
	if (!tuneData || BarkReader{record, out, {}}.read(tuneData))
		return true;
	out = {};
	return false;
}

}
