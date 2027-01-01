#include "IntroExtraDataConvert.h"
#include "cdcResource/BlockCopy.h"
#include "cdcResource/DTPTypes.h"

namespace cdc {
namespace {

using Block = SectionBlock;

constexpr uint32_t billboardBytes = 0x48, lensFlareBytes = 0x16C, deferredBytes = 0x11C;

template<class T>
bool runtimeObject(const Block& block, uint32_t offset, T *&out) {
	uintptr_t address;
	if (!block.pointer(offset, address))
		return false;
	out = reinterpret_cast<T*>(address);
	return true;
}

bool billboards(const SectionRecord& record, const Block& owner, uint32_t offset, uint32_t count, std::vector<Billboard>& result) {
	return forEach(record, owner, offset, count, billboardBytes, [&](const Block& block, uint32_t) {
		Billboard& out = result.emplace_back();
		COPY_WORDS(Billboard, u0, mode, 0x04, 0x1C);
		COPY_WORDS(Billboard, mode2, mode2, 0x1C, 0x44); // the largest of the union
		COPY_WORDS(Billboard, depthFuncLE, depthFuncLE, 0x44, 0x45);
		return runtimeObject(block, 0x00, out.material);
	});
}

bool textures(const Block& block, uint32_t offset, TextureMap *(&out)[4]) {
	for (uint32_t i = 0; i < 4; i++)
		if (!runtimeObject(block, offset + i*4, out[i]))
			return false;
	return true;
}

bool lensFlare(const SectionRecord& record, uintptr_t address, NativeIntroExtraData& native) {
	LensFlareAndCoronaExtraData& out = native.lensFlare;
	Block block;
	if (!block.find(record, address, 1, lensFlareBytes))
		return false;
	COPY_WORDS(LensFlareAndCoronaExtraData, float0, float0, 0x00, 0x04);
	out.numBillboards = block.raw(0x04);
	COPY_WORDS(LensFlareAndCoronaExtraData, zoffset, plainVectors, 0x0C, 0xE0);
	COPY_WORDS(LensFlareAndCoronaExtraData, gapF4, offset, 0xF4, 0x16C);
	if (!billboards(record, block, 0x08, out.numBillboards, native.billboards) ||
		!textures(block, 0xE0, out.texture) || !runtimeObject(block, 0xF0, out.material))
		return false;
	out.billboards = native.billboards.empty() ? nullptr : native.billboards.data();
	return true;
}

bool deferred(const SectionRecord& record, uintptr_t address, NativeIntroExtraData& native) {
	DeferredRenderingExtraData& out = native.deferred;
	Block block;
	if (!block.find(record, address, 1, deferredBytes))
		return false;
	COPY_WORDS(DeferredRenderingExtraData, gap0, plainVectors, 0x00, 0x64);
	COPY_WORDS(DeferredRenderingExtraData, gap74, byteD8, 0x74, 0xD9);
	COPY_WORDS(DeferredRenderingExtraData, lightRatherThanCorona, gapE3, 0xE0, 0x114);
	out.numBillboards = block.raw(0x114);
	if (!billboards(record, block, 0x118, out.numBillboards, native.billboards) ||
		!textures(block, 0x64, out.texture) || !runtimeObject(block, 0xDC, out.material))
		return false;
	out.billboards = native.billboards.empty() ? nullptr : native.billboards.data();
	return true;
}

bool triggerVolume(const SectionRecord& record, uintptr_t address, NativeIntroExtraData& native) {
	Block block;
	if (!block.find(record, address, 1, sizeof(native.trigger)))
		return false;
	copyWords(block, 0, sizeof(native.trigger), reinterpret_cast<char*>(&native.trigger));
	return true;
}

bool uberObject(const SectionRecord& record, uintptr_t address, NativeIntroExtraData& native) {
	Block block;
	if (!block.find(record, address, 1, 0xE1)) return false;
	auto& out = native.uber;
	COPY_WORDS(dtp::IntroDataUberObject, type, gap4, 0, 0x18);
	COPY_WORDS(dtp::IntroDataUberObject, gap1C, gap2D, 0x1C, 0x30);
	COPY_WORDS(dtp::IntroDataUberObject, gap34, numEMail, 0x34, 0x48);
	out.numConditionalEMail = block.raw(0x4C);
	out.byte58 = static_cast<uint8_t>(block.start[0x58]);
	out.keycode = block.word(0x5C);
	out.ireader = block.word(0x60);
#ifdef ICARUS_NATIVE_RESOURCES
	// A pointer to the DTP record, unlike the keycode
	if (const uintptr_t paper = block.address(0x64))
		native.newspaper = convertDtp(record, paper, static_cast<dtp::Newspaper*>(nullptr));
	out.newspaper = static_cast<dtp::Newspaper*>(native.newspaper.get());
#else
	out.newspaper = reinterpret_cast<dtp::Newspaper*>(block.address(0x64));
#endif
	out.numLoot = static_cast<uint8_t>(block.start[0xD9]);
	out.numDefaultPrograms = static_cast<uint8_t>(block.start[0xE0]);
	auto copyIds = [&](uint32_t slot, uint32_t count, std::vector<uint32_t>& ids) {
		return forEach(record, block, slot, count, 4, [&](const Block& id, uint32_t) {
			ids.push_back(id.word(0));
			return true;
		});
	};
	if (!copyIds(0x18, out.numStartEvents, native.startEvents) || !copyIds(0x48, out.numEMail, native.email) ||
		!copyIds(0x88, out.numDefaultPrograms, native.programs)) return false;
	if (out.HasLinks()) {
		out.numLinks = static_cast<uint8_t>(block.start[0xD8]);
		if (!forEach(record, block, 0x68, out.numLinks, 0xC, [&](const Block& entry, uint32_t) {
			copyWords(entry, 0, 0xC, reinterpret_cast<char*>(&native.links.emplace_back()));
			return true;
		})) return false;
		out.links = native.links.empty() ? nullptr : native.links.data();
		out.numMotions = static_cast<uint8_t>(block.start[0xDC]);
		if (!forEach(record, block, 0x78, out.numMotions, 0x20, [&](const Block& entry, uint32_t) {
			copyWords(entry, 0, 0x20, reinterpret_cast<char*>(&native.motions.emplace_back()));
			return true;
		})) return false;
		out.motions = native.motions.empty() ? nullptr : native.motions.data();
		if ((out.linkedElevator == out.IsElevator || out.linkedElevator == out.IsElevatorButton) && block.address(0x30)) {
			if (!copyIds(0x30, 2, native.elevatorIds)) return false;
			out.elevatorIds = native.elevatorIds.data();
		}
	}
	native.items.resize(out.numLoot);
	if (!forEach(record, block, 0x6C, out.numLoot, 0xC, [&](const Block& entry, uint32_t index) {
		auto& items = native.items[index];
		auto& loot = native.loot.emplace_back();
		loot.sectionIndex = entry.word(0);
		loot.numItems = entry.raw(4);
		if (!forEach(record, entry, 8, loot.numItems, 0x24, [&](const Block& item, uint32_t) {
			copyWords(item, 0, 0x24, reinterpret_cast<char*>(&items.emplace_back()));
			return true;
		})) return false;
		loot.items = items.empty() ? nullptr : items.data();
		return true;
	})) return false;
	out.startEvents = native.startEvents.empty() ? nullptr : native.startEvents.data();
	out.email = native.email.empty() ? nullptr : native.email.data();
	out.defaultPrograms = native.programs.empty() ? nullptr : native.programs.data();
	out.loot = native.loot.empty() ? nullptr : native.loot.data();
	return true;
}

bool playerData(const SectionRecord& record, uintptr_t address, NativeIntroExtraData& native) {
	Block block;
	if (!block.find(record, address, 1, 0x44) || block.raw(0) != dtp::IntroDataPlayer::kType) return false;
	auto& out = native.player;
	COPY_WORDS(dtp::IntroDataPlayer, type, dwordC, 0, 0x10);
	out.numItems = block.raw(0x10);
	COPY_WORDS(dtp::IntroDataPlayer, flags, playerModel, 0x18, 0x30);
	COPY_WORDS(dtp::IntroDataPlayer, dword34, dword34, 0x34, 0x3C);
	out.numAugmentations = block.raw(0x3C);
	if (!forEach(record, block, 0x14, out.numItems, sizeof(dtp::InitialItem), [&](const Block& item, uint32_t) {
		copyWords(item, 0, sizeof(dtp::InitialItem), reinterpret_cast<char*>(&native.initialItems.emplace_back()));
		return true;
	}) || !forEach(record, block, 0x40, out.numAugmentations, 0xC, [&](const Block& entry, uint32_t) {
		auto& upgrades = native.upgrades.emplace_back();
		if (!forEach(record, entry, 8, entry.raw(4), 4, [&](const Block& index, uint32_t) {
			upgrades.push_back(index.word(0));
			return true;
		})) return false;
		native.augmentations.push_back({entry.word(0), uint32_t(upgrades.size()), upgrades.empty() ? nullptr : upgrades.data()});
		return true;
	})) return false;
	out.items = native.initialItems.empty() ? nullptr : native.initialItems.data();
	out.augmentations = native.augmentations.empty() ? nullptr : native.augmentations.data();
	return true;
}

// What a person does while nothing happens
bool behaviours(const SectionRecord& record, const Block& npc, NativeIntroExtraData& native) {
	const uint32_t count = npc.word(0x54);
	uintptr_t address;
	Block list;
	if (!npc.pointer(0x50, address) || (count && !list.find(record, address, count, 0x10)))
		return false;
	native.behaviours.resize(count);
	native.occupations.resize(count);
	native.occupationEntries.resize(count);
	for (uint32_t i = 0; i < count; i++) {
		auto& behaviour = native.behaviours[i];
		uintptr_t at;
		Block set, entries;
		if (!list.pointer(i * 0x10 + 4, at))
			return false;
		behaviour = {list.word(i * 0x10), {nullptr}, {list.word(i * 0x10 + 8), list.word(i * 0x10 + 12)}};
		const bool atAnchor = behaviour.kind == dtp::NpcBehaviour::AtAnchor;
		if ((behaviour.kind != dtp::NpcBehaviour::Here && !atAnchor) || !at)
			continue;
		dtp::NpcAtAnchor& place = native.occupations[i];
		if (atAnchor) {
			Block anchor;
			if (!anchor.find(record, at, 1, 0x18))
				return false;
			place.anchor = anchor.word(0);
			place.section = anchor.word(4);
			at += 8;
		}
		if (!set.find(record, at, 1, 0x10) || !set.pointer(0xC, at))
			return false;
		auto& out = place.list;
		out = {{set.word(0), set.word(4)}, set.word(8), nullptr};
		if (out.count && !entries.find(record, at, out.count, 0x20))
			return false;
		auto& converted = native.occupationEntries[i];
		converted.resize(out.count);
		for (uint32_t k = 0; k < out.count; k++) {
			uint32_t words[8];
			for (uint32_t w = 0; w < 8; w++)
				words[w] = entries.word(k * 0x20 + w * 4);
			static_assert(sizeof words == sizeof(dtp::NpcOccupation));
			std::memcpy(&converted[k], words, sizeof words);
		}
		out.entries = converted.data();
		if (atAnchor)
			behaviour.atAnchor = &place;
		else
			behaviour.here = &out;
	}
	native.npc.behaviours = native.behaviours.data();
	native.npc.numBehaviours = count;
	return true;
}

bool npcData(const SectionRecord& record, uintptr_t address, NativeIntroExtraData& native) {
	Block block, voice;
	if (!block.find(record, address, 1, 4))
		return false;
	auto& out = native.npc;
	out.type = block.raw(0);
	out.ownVoice = 0xFFFF;
	out.weapon = out.grenade = -1;
	if (out.type != dtp::IntroDataNpc::kType) // of another kind, which may be shorter
		return true;
	uintptr_t voiceAt;
	if (!block.find(record, address, 1, 0x78) || !block.pointer(0x3C, voiceAt))
		return false;
	COPY_WORDS(dtp::IntroDataNpc, unknown4, unknown1C, 0x04, 0x38);
#ifdef ICARUS_NATIVE_RESOURCES
	const auto *settings = block.slot(0x38);
	out.settings = settings && settings->kind == 4 ? block.raw(0x38) : 0;
#endif
	COPY_WORDS(dtp::IntroDataNpc, unknown40, unknown4C, 0x40, 0x50);
	COPY_WORDS(dtp::IntroDataNpc, unknown58, health, 0x58, 0x64);
	COPY_WORDS(dtp::IntroDataNpc, weapon, numItems, 0x64, 0x74);
	if (!forEach(record, block, 0x74, out.numItems, sizeof(dtp::NpcItem), [&](const Block& item, uint32_t) {
		copyWords(item, 0, sizeof(dtp::NpcItem), reinterpret_cast<char*>(&native.npcItems.emplace_back()));
		return true;
	}))
		return false;
	out.items = native.npcItems.data();
	if (voiceAt) {
		if (!voice.find(record, voiceAt, 1, 8))
			return false;
		native.voice = {voice.word(0), static_cast<uint16_t>(voice.word(4))};
		out.voice = &native.voice;
	}
	return behaviours(record, block, native);
}

}

std::unique_ptr<NativeIntroExtraData> convertIntroExtraData(const SectionRecord& record, uintptr_t address, uint32_t family) {
	if (!NativeIntroExtraData::handles(family))
		return nullptr;
	auto native = std::make_unique<NativeIntroExtraData>();
	native->family = family;
	auto convert = family == NativeIntroExtraData::UberObject ? uberObject :
		family == NativeIntroExtraData::Player ? playerData :
		family == NativeIntroExtraData::Npc ? npcData :
		family == NativeIntroExtraData::LensFlare ? lensFlare :
		family == NativeIntroExtraData::TriggerVolume ? triggerVolume : deferred;
	if (!convert(record, address, *native))
		return nullptr;
	return native;
}

// It begins like the extra data of a light in a level
std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, DeferredRenderingExtraData*) {
	std::shared_ptr<NativeIntroExtraData> native = convertIntroExtraData(record, address, NativeIntroExtraData::Deferred);
	return native ? std::shared_ptr<void>(native, &native->deferred) : nullptr;
}

}
