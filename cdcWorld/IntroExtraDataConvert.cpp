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
	COPY_WORDS(DeferredRenderingExtraData, lightRatherThanCorona, animations, 0xE0, 0x114);
	out.numBillboards = block.raw(0x114);
	if (!billboards(record, block, 0x118, out.numBillboards, native.billboards) ||
		!textures(block, 0x64, out.texture) || !runtimeObject(block, 0xDC, out.material))
		return false;
	out.billboards = native.billboards.empty() ? nullptr : native.billboards.data();
	return true;
}

bool triggerVolume(const SectionRecord& record, uintptr_t address, NativeIntroExtraData& native) {
	Block block;
	for (const uint32_t size : {uint32_t(sizeof(native.trigger)), TriggerVolumeExtraData::planeSize, TriggerVolumeExtraData::plainSize})
		if (block.find(record, address, 1, size)) {
			copyWords(block, 0, size, reinterpret_cast<char*>(&native.trigger));
			return true;
		}
	return false;
}

bool deadBody(const SectionRecord& record, uintptr_t address, NativeIntroExtraData& native) {
	Block block;
	if (!block.find(record, address, 1, 0xC))
		return false;
	auto& out = native.deadBody;
	out.type = block.word(0);
	out.numItems = block.raw(4);
	if (!forEach(record, block, 8, out.numItems, sizeof(dtp::LootItem), [&](const Block& item, uint32_t) {
		copyWords(item, 0, sizeof(dtp::LootItem), reinterpret_cast<char*>(&native.bodyItems.emplace_back()));
		return true;
	}))
		return false;
	out.items = native.bodyItems.data();
	return true;
}

bool uberObject(const SectionRecord& record, uintptr_t address, NativeIntroExtraData& native) {
	Block block;
	if (!block.find(record, address, 1, 0xE1)) return false;
	auto& out = native.uber;
	COPY_WORDS(dtp::IntroDataUberObject, type, gap4, 0, 0x18);
	COPY_WORDS(dtp::IntroDataUberObject, gap20, gap2D, 0x20, 0x30);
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
		out.soundRoom = int32_t(block.word(0x90));
		out.numSettings = static_cast<uint8_t>(block.start[0x25]);
		if (!forEach(record, block, 0x1C, out.numSettings, 8, [&](const Block& entry, uint32_t) {
			auto& setting = native.settings.emplace_back();
			setting.id = entry.word(0);
			return entry.wordAt(record, 4, setting.value);
		})) return false;
		out.settings = native.settings.data();
		out.cannotBeDamaged = static_cast<uint8_t>(block.start[0xC4]);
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

// What a person does by itself
bool start(const SectionRecord& record, const Block& npc, NativeIntroExtraData& native) {
	auto& out = native.npc;
	out.start = npc.word(0x54);
	uintptr_t address;
	Block block;
	if (out.start != dtp::IntroDataNpc::Walks && out.start != dtp::IntroDataNpc::Occupied)
		return true;
	if (!npc.pointer(0x58, address))
		return false;
	if (!address)
		return true;
	if (out.start == dtp::IntroDataNpc::Walks) {
		if (!block.find(record, address, 1, 8) || !block.pointer(0, native.routeSet))
			return false;
		native.route.node = int32_t(block.word(4));
		out.route = &native.route;
		return true;
	}
	auto& behaviour = native.behaviour;
	if (!block.find(record, address, 1, 0x10) || !block.pointer(4, address))
		return false;
	behaviour = {block.word(0), {nullptr}, {block.word(8), block.word(12)}};
	out.behaviour = &behaviour;
	const bool atAnchor = behaviour.kind == dtp::NpcBehaviour::AtAnchor;
	if ((behaviour.kind != dtp::NpcBehaviour::Here && !atAnchor) || !address)
		return true;
	dtp::NpcAtAnchor& place = native.occupation;
	if (atAnchor) {
		if (!block.find(record, address, 1, 0x18))
			return false;
		place.anchor = block.word(0);
		place.section = block.word(4);
		address += 8;
	}
	if (!convertOccupations(record, address, place.list, native.occupationEntries))
		return false;
	if (atAnchor)
		behaviour.atAnchor = &place;
	else
		behaviour.here = &place.list;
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
	COPY_WORDS(dtp::IntroDataNpc, flags, health, 0x5C, 0x64);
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
	return start(record, block, native);
}

}

bool convertOccupations(const SectionRecord& record, uintptr_t address, dtp::NpcOccupations& out, std::vector<dtp::NpcOccupation>& converted) {
	constexpr uint32_t stride = sizeof(dtp::NpcOccupation);
	Block set, entries;
	if (!set.find(record, address, 1, 0x10) || !set.pointer(0xC, address))
		return false;
	out = {set.word(0), set.word(4), set.word(8), nullptr};
	if (out.count && !entries.find(record, address, out.count, stride))
		return false;
	converted.resize(out.count);
	for (uint32_t i = 0; i < out.count; i++) {
		uint32_t words[stride / 4];
		for (uint32_t w = 0; w < stride / 4; w++)
			words[w] = entries.word(i * stride + w * 4);
		std::memcpy(&converted[i], words, stride);
	}
	out.entries = converted.data();
	return true;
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
		family == NativeIntroExtraData::TriggerVolume ? triggerVolume :
		family == NativeIntroExtraData::DeadBody ? deadBody : deferred;
	if (!convert(record, address, *native))
		return nullptr;
	return native;
}

// It begins like the extra data of a light in a level
std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, EffectLight*) {
	struct Native { NativeIntroExtraData extra; EffectLight light; };
	Block block;
	auto native = std::make_shared<Native>();
	EffectLight& out = native->light;
	if (!block.find(record, address, 1, 0x12C) || !deferred(record, address, native->extra))
		return nullptr;
	static_cast<DeferredRenderingExtraData&>(out) = native->extra.deferred;
	out.shape = uint16_t(block.raw(0x11C));
	out.weaponMarker = block.word(0x120), out.placeKind = block.word(0x124), out.place = block.word(0x128);
	return {native, &native->light};
}

}
