#include "DTPTypes.h"
#ifdef ICARUS_NATIVE_RESOURCES
#include "BlockCopy.h"
#include "cdc/dtp/lookat.h"
#include "cdc/dtp/objectproperties/intermediatemesh.h"
#include "cdc/dtp/objecttypes/uberobject.h"
#include "cdcScript/NativeInit.h"
#include "cdcSound/CinematicCues.h"
#include "cdcSound/SoundConvert.h"
#include "cdcWorld/Scenario.h"
#include "game/LightAnimation.h"
#include "game/LogicInput.h"
#include "game/dtp/augmentation.h"
#include "game/dtp/camerashake.h"
#include "game/dtp/gfxvideo.h"
#include "game/dtp/hiteffect.h"
#include "game/dtp/objective.h"
#include "game/dtp/pickup.h"
#include "game/dtp/playercontrols.h"
#include "game/dtp/weaponsettings.h"
#include "input/Input.h"
#include <map>

namespace cdc {
namespace {

struct Blocks {
	std::vector<std::shared_ptr<void>> allocations;

	template<class T>
	T *allocate(uint32_t count) {
		if (!count) return nullptr;
		auto elements = std::make_shared<T[]>(count);
		T *start = elements.get();
		allocations.emplace_back(std::move(elements));
		return start;
	}

	bool string(const SectionRecord& record, const SectionBlock& block, uint32_t offset, const char *&result) {
		const char *borrowed;
		if (!block.string(record, offset, borrowed)) return false;
		result = nullptr;
		if (borrowed) {
			const auto length = static_cast<uint32_t>(std::strlen(borrowed) + 1);
			auto *text = allocate<char>(length);
			std::memcpy(text, borrowed, length);
			result = text;
		}
		return true;
	}
};

template<class T, class Fill>
std::shared_ptr<void> convert(const SectionRecord& record, uintptr_t address, uint32_t bytes, Fill fill, uint32_t alignment = 4) {
	SectionBlock block;
	if (!block.find(record, address, 1, bytes, alignment)) return {};
	struct Value : Blocks { T data {}; };
	auto native = std::make_shared<Value>();
	if (!fill(block, native->data, *native)) return {};
	return {native, &native->data};
}

template<class T, class Fill>
bool array(const SectionRecord& record, const SectionBlock& owner, uint32_t offset, uint32_t count,
	uint32_t stride, Blocks& storage, T *&out, Fill fill, uint32_t alignment = 4) {
	uintptr_t address;
	if (!owner.pointer(offset, address)) return false;
	SectionBlock block;
	if (count && !block.find(record, address, count, stride, alignment)) return false;
	out = storage.allocate<T>(count);
	for (uint32_t i = 0; i < count; ++i) {
		if (!block.find(record, address + i * stride, 1, stride, alignment) || !fill(block, out[i]))
			return false;
	}
	return true;
}

struct LogicNodes {
	const SectionRecord& record;
	Blocks& storage;
	// A repeated address shares its data. A null value means that it is on
	// the active path, which the game's recursive evaluator cannot process.
	std::map<std::pair<uintptr_t, uint32_t>, void*> seen;

	bool node(const SectionBlock& owner, uint32_t offset, LogicInputNode& out, uint32_t depth) {
		if (depth >= 64) return false;
		out.type = owner.raw(offset);
		out.prevInRange = static_cast<uint8_t>(owner.start[offset + 8]);
		uintptr_t address;
		if (!owner.pointer(offset + 4, address)) return false;
		if (!address) return true;
		if (out.type > 5 || address % 4) return false;
		const auto [it, fresh] = seen.try_emplace({address, out.type}, nullptr);
		if (!fresh) {
			out.dword4 = it->second;
			return out.dword4 != nullptr;
		}
		if (!data(address, out, depth)) return false;
		it->second = out.dword4;
		return true;
	}

	template<class T>
	bool scalar(uintptr_t address, LogicInputNode& out) {
		SectionBlock block;
		if (!block.find(record, address, 1, sizeof(T))) return false;
		auto *value = storage.allocate<T>(1);
		copyWords(block, 0, sizeof(T), reinterpret_cast<char*>(value));
		out.dword4 = value;
		return true;
	}

	bool data(uintptr_t address, LogicInputNode& out, uint32_t depth) {
		SectionBlock block;
		switch (out.type) {
		case 0: case 5: return scalar<LogicInputNode0or5>(address, out);
		case 1: {
			struct Axis { LogicInputNode1 node; Deadzone deadzone; };
			if (!block.find(record, address, 1, sizeof(LogicInputNode1))) return false;
			auto *value = storage.allocate<Axis>(1);
			copyWords(block, 0, sizeof(LogicInputNode1), reinterpret_cast<char*>(&value->node));
			if (value->node.hasCustomDeadzone && !block.find(record, address, 1, sizeof(Axis))) return false;
			out.dword4 = &value->node;
			return true;
		}
		case 2: {
			if (!block.find(record, address, 1, 0xC)) return false;
			auto *gate = storage.allocate<LogicInputNode2>(1);
			gate->any = block.raw(0);
			gate->count = block.raw(4);
			out.dword4 = gate;
			return array(record, block, 8, gate->count, 0xC, storage, gate->nodes,
				[&](const SectionBlock& child, LogicInputNode& value) { return node(child, 0, value, depth + 1); });
		}
		case 3: {
			if (!block.find(record, address, 1, 0x20)) return false;
			auto *sequence = storage.allocate<LogicInputNode3>(1);
			copyWords(block, 0, 0xC, reinterpret_cast<char*>(sequence));
			sequence->childCount = block.raw(0x18);
			out.dword4 = sequence;
			return node(block, 0xC, sequence->node, depth + 1) &&
				array(record, block, 0x1C, sequence->childCount, 0x14, storage, sequence->nodesExt,
					[&](const SectionBlock& entry, LogicInputNodeExt& value) {
						copyWords(entry, 0, 8, reinterpret_cast<char*>(&value));
						return node(entry, 8, value.node, depth + 1);
					});
		}
		case 4: return scalar<LogicInputNode4>(address, out);
		default: return false;
		}
	}
};

template<class T>
std::shared_ptr<void> scalarDtp(const SectionRecord& record, uintptr_t address, uint32_t alignment) {
	return convert<T>(record, address, sizeof(T), [](const auto& block, T& out, Blocks&) {
		copyWords(block, 0, sizeof(T), reinterpret_cast<char*>(&out));
		return true;
	}, alignment);
}

}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, LogicInputBlob*) {
	return convert<LogicInputBlob>(record, address, 0x10, [&](const auto& block, auto& out, Blocks& storage) {
		LogicNodes nodes{record, storage, {}};
		return storage.string(record, block, 0, out.name) && nodes.node(block, 4, out.mainNode, 0);
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::Pickup*) {
	return convert<dtp::Pickup>(record, address, 0x4C, [&](const auto& block, auto& out, Blocks& storage) {
		out.dword0 = block.word(0);
		out.texture8 = block.word(8);
		out.texture10 = block.word(0x10);
		out.scaleform14 = block.template opaque<void>(0x14);
		COPY_WORDS(dtp::Pickup, dword18, dtpId48, 0x18, 0x4C);
		return storage.string(record, block, 4, out.scaleformPath4) &&
			storage.string(record, block, 0xC, out.scaleformPathC);
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::Objective*) {
	return convert<dtp::Objective>(record, address, 0x34, [&](const auto& block, auto& out, Blocks& storage) {
		COPY_WORDS(dtp::Objective, titleStringIndex, noAlarmXP, 0, 0x24);
		out.numRestrictedDomains = block.raw(0x28);
		out.numLocatorGroups = block.raw(0x2C);
		return array(record, block, 0x24, out.numRestrictedDomains, 8, storage, out.restrictedDomains,
			[&](const SectionBlock& domain, dtp::ObjectiveRestrictedDomain& value) {
				value.dword0 = domain.word(0);
				return storage.string(record, domain, 4, value.groupName);
			}) &&
			array(record, block, 0x30, out.numLocatorGroups, 0x18, storage, out.locatorGroups,
				[&](const SectionBlock& group, dtp::ObjectiveLocatorGroup& value) {
					value.introId = group.word(0);
					value.mode = group.word(4);
					value.numStreamUnitIds = group.raw(8);
					value.numLocators = group.raw(0x10);
					return array(record, group, 0xC, value.numStreamUnitIds, 2, storage, value.streamUnitIds,
						[](const SectionBlock& id, uint16_t& dst) {
							std::memcpy(&dst, id.start, sizeof(dst));
							return true;
						}, 2) &&
						array(record, group, 0x14, value.numLocators, 8, storage, value.locators,
							[](const SectionBlock& locator, dtp::ObjectiveLocator& dst) {
								dst.introId = locator.word(0);
								dst.startActive = locator.start[4] != 0;
								dst.suppressDefaultLocator = locator.start[5] != 0;
								return true;
							});
				});
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::Mission*) {
	return scalarDtp<dtp::Mission>(record, address, 2);
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::NpcSettings*) {
	return convert<dtp::NpcSettings>(record, address, 0x2EC, [&](const auto& block, auto& out, Blocks& storage) {
		COPY_WORDS(dtp::NpcSettings, unknown0, numIgnoredNoises, 0, 0x1D8);
		COPY_WORDS(dtp::NpcSettings, unknown1DC, unknown1DC, 0x1DC, 0x268);
		uint32_t *ignored = nullptr;
		if (!array(record, block, 0x1D8, out.numIgnoredNoises, 4, storage, ignored,
			[](const SectionBlock& kind, uint32_t& dst) { dst = kind.raw(0); return true; }))
			return false;
		out.ignoredNoises = ignored;
		COPY_WORDS(dtp::NpcSettings, unknown2B8, nearDistance, 0x2B8, 0x2EC);
		auto curve = [&](uint32_t offset, dtp::ReactionCurve& curve) {
			curve.count = block.raw(offset);
			dtp::ReactionCurve::Point *points = nullptr;
			const bool valid = array(record, block, offset + 4, curve.count, sizeof(*points), storage, points,
				[](const SectionBlock& point, dtp::ReactionCurve::Point& dst) {
					copyWords(point, 0, sizeof(dst), reinterpret_cast<char*>(&dst));
					return true;
				});
			curve.points = points;
			return valid;
		};
		return curve(0x268, out.disturbanceFull) && curve(0x280, out.disturbancePartly) &&
			curve(0x298, out.threatFull) && curve(0x2B0, out.threatPartly);
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::WeaponSettings*) {
	return convert<dtp::WeaponSettings>(record, address, 0x6A8, [&](const auto& block, auto& out, Blocks& storage) {
		copyWords(block, 0, 0x6A4, reinterpret_cast<char*>(&out));
		return array(record, block, 0x6A4, out.numMarks, sizeof(dtp::BulletMark), storage, out.marks,
			[](const SectionBlock& mark, dtp::BulletMark& dst) {
				copyWords(mark, 0, sizeof(dst), reinterpret_cast<char*>(&dst));
				return true;
			});
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::CameraShake*) {
	return convert<dtp::CameraShake>(record, address, sizeof(dtp::CameraShake), [](const auto& block, auto& out, Blocks&) {
		copyWords(block, 0, sizeof(out), reinterpret_cast<char*>(&out));
		return true;
	});
}

template<class T>
static std::shared_ptr<void> lightAnimation(const SectionRecord& record, uintptr_t address) {
	return convert<T>(record, address, 0xC, [&](const auto& block, auto& out, Blocks& storage) {
		copyWords(block, 0, 8, reinterpret_cast<char*>(&out));
		typename T::Key *keys = nullptr;
		const bool good = array(record, block, 8, out.numKeys, sizeof(typename T::Key), storage, keys, [](const auto& item, auto& key) {
			copyWords(item, 0, sizeof(key), reinterpret_cast<char*>(&key));
			return true;
		});
		out.keys = keys;
		return good;
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::LightColors*) {
	return lightAnimation<dtp::LightColors>(record, address);
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::LightRotations*) {
	return lightAnimation<dtp::LightRotations>(record, address);
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::HitEffects*) {
	return convert<dtp::HitEffects>(record, address, 0x10, [&](const auto& block, auto& out, Blocks&) {
		copyWords(block, 0, 0x10, reinterpret_cast<char*>(&out));
		for (uint32_t i = 0; i <= dtp::HitEffects::most; i++) {
			SectionBlock choice;
			if (!choice.find(record, address + 0x10 + i * 0x10, 1, 4)) return false;
			if ((out.choices[i].bits = choice.raw(0)) == dtp::HitEffects::end) return true;
			if (!choice.find(record, address + 0x10 + i * 0x10, 1, 0x10)) return false;
			copyWords(choice, 0, 0x10, reinterpret_cast<char*>(&out.choices[i]));
		}
		return false; // without an end
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::HitEffect*) {
	return convert<dtp::HitEffect>(record, address, 8, [&](const auto& block, auto& out, Blocks& storage) {
		uintptr_t parts;
		if (!block.pointer(4, parts) || !parts) return false;
		out.file = block.raw(0); // a pointer, but the payload keeps the id
		// The parts stay as they are, only sounds and calls become an index
		using Part = dtp::HitEffect::Part;
		std::vector<uint32_t> words;
		std::vector<dtp::SoundPlex*> sounds;
		std::vector<dtp::HitEffect::Call> calls;
		const auto plexes = std::make_shared<NativeSounds>();
		while (true) {
			SectionBlock part;
			const uintptr_t at = parts + words.size() * 4;
			if (!part.find(record, at, 1, 2)) return false;
			uint16_t bits;
			std::memcpy(&bits, part.start, 2);
			if (bits == Part::end) break;
			const uint32_t count = 2 + (bits >> 12);
			if (words.size() + count > dtp::HitEffect::mostWords || !part.find(record, at, count, 4)) return false;
			const size_t first = words.size();
			words.resize(first + count);
			copyWords(part, 0, count * 4, reinterpret_cast<char*>(&words[first]));
			if ((bits & 3) == Part::Sound) {
				uintptr_t address;
				dtp::SoundPlex *sound;
				if (count < 4 || !part.pointer(0xC, address) || !plexes->convert(record, address, sound)) return false;
				words[first + 3] = uint32_t(sounds.size());
				sounds.push_back(sound);
			} else if ((bits & 3) == Part::Effect && count > 2) {
				const uint16_t type = uint16_t(words[first + 2]);
				if (type == dtp::HitEffect::Light) {
					if (count < 5) return false;
					words[first + 3] = part.raw(0xC);
				} else if (type == dtp::HitEffect::CallScript) {
					uintptr_t address;
					CinematicCue call;
					if (count < 4 || !part.pointer(0xC, address)) return false;
					if (!CINEMATIC_ReadCall(record, address, call)) call = {}; // the rest works without it
					words[first + 3] = uint32_t(calls.size());
					calls.push_back({call.script, call.object});
				}
			}
		}
		words.push_back(Part::end);
		auto *copy = storage.allocate<uint32_t>(uint32_t(words.size()));
		std::copy(words.begin(), words.end(), copy);
		out.parts = reinterpret_cast<const Part*>(copy);
		auto *list = storage.allocate<dtp::SoundPlex*>(uint32_t(sounds.size()));
		std::copy(sounds.begin(), sounds.end(), list);
		out.sounds = list;
		auto *callList = storage.allocate<dtp::HitEffect::Call>(uint32_t(calls.size()));
		std::copy(calls.begin(), calls.end(), callList);
		out.calls = callList;
		storage.allocations.push_back(plexes);
		return true;
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::ParticleKinds*) {
	return convert<dtp::ParticleKinds>(record, address, 0x10, [&](const auto& block, auto& out, Blocks& storage) {
		out.numKinds = block.raw(0xC);
		return array(record, block, 8, out.numKinds, 0x244, storage, out.kinds,
			[&](const SectionBlock& block, dtp::ParticleKind& out) {
				copyWords(block, 0, 0x208, reinterpret_cast<char*>(&out));
				COPY_WORDS(dtp::ParticleKind, numSpeeds, pad210, 0x20C, 0x21C);
				out.material = block.template opaque<IMaterial>(0x21C);
				COPY_WORDS(dtp::ParticleKind, pad220, pad22C, 0x220, 0x244);
				using Kind = dtp::ParticleKind;
				for (const uint32_t offset : {offsetof(Kind, start), offsetof(Kind, turnsSpeed), offsetof(Kind, attached), offsetof(Kind, turnsPlace)}) {
					auto& marker = *reinterpret_cast<Kind::Marker*>(reinterpret_cast<char*>(&out) + offset);
					uintptr_t at;
					SectionBlock value;
					marker.at = 0;
					if (!block.pointer(offset + 4, at) || (at && !value.find(record, at, 1, 2, 2))) return false;
					int16_t place = 0;
					if (at && marker.kind != 1) std::memcpy(&place, value.start, 2);
					marker.at = uint32_t(int32_t(place));
				}
				dtp::ParticleKind::SpeedKey *speeds;
				const bool valid = array(record, block, 0x208, out.numSpeeds & 15, 8, storage, speeds,
					[](const SectionBlock& key, dtp::ParticleKind::SpeedKey& dst) {
						copyWords(key, 0, 8, reinterpret_cast<char*>(&dst));
						return true;
					});
				out.speeds = speeds;
				return valid;
			});
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::Augmentation*) {
	return convert<dtp::Augmentation>(record, address, 0x10, [&](const auto& block, auto& out, Blocks& storage) {
		out.numNodes = block.raw(0);
		out.numLinks = block.raw(8);
		return array(record, block, 4, out.numNodes, sizeof(dtp::AugmentationNode), storage, out.nodes,
			[](const SectionBlock& node, dtp::AugmentationNode& dst) {
				copyWords(node, 0, sizeof(dst), reinterpret_cast<char*>(&dst));
				return true;
			}) &&
			array(record, block, 0xC, out.numLinks, sizeof(dtp::AugmentationLink), storage, out.links,
				[](const SectionBlock& link, dtp::AugmentationLink& dst) {
					dst = {link.word(0), link.word(4)};
					return true;
				});
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, NativeSmartInit*) { // see ReadSmartInit
	return convert<NativeSmartInit>(record, address, 0x28, [&](const auto& block, auto& out, Blocks&) {
		out.variable = reinterpret_cast<uint8_t*>(address);
		out.type = uint8_t(block.start[0x1F]);
		out.readOnly = block.start[0x24] & 1;
		const bool isBool = out.type == NativeSmartInit::BOOL;
		uintptr_t number;
		if (!isBool && out.type != NativeSmartInit::INT && out.type != NativeSmartInit::FLOAT && out.type != NativeSmartInit::OBJECT)
			return true;
		if (!block.pointer(0x20, number)) return false;
		SectionBlock value;
		const bool isObject = out.type == NativeSmartInit::OBJECT;
		if (number && !value.find(record, number, 1, isBool ? 1 : isObject ? 8 : 4, isBool ? 1 : 4)) return false;
		out.value = !number ? 0 : isBool ? value.start[0] != 0 : value.raw(0);
		out.hasParameters = number && isObject && value.raw(4) != 0;
		return true;
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, NativeAction*) {
	return convert<NativeAction>(record, address, 0x10, [&](const auto& block, auto& out, Blocks& storage) {
		out.kind = uint8_t(block.start[5]);
		const uint32_t count = block.word(8);
		SectionBlock kinds;
		uintptr_t list;
		if (count) {
			if (!block.pointer(0xC, list) || !kinds.find(record, list, count, 1, 1)) return false;
			out.numKinds = count;
			out.kinds = reinterpret_cast<const uint8_t*>(kinds.start); // stays with the record
		}
		return storage.string(record, block, 0, out.name);
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::AugmentationUpgrade*) {
	return scalarDtp<dtp::AugmentationUpgrade>(record, address, 4);
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::EMail*) {
	return convert<dtp::EMail>(record, address, sizeof(dtp::EMail), [](const auto& block, auto& out, Blocks&) {
		copyWords(block, 0, sizeof(out), reinterpret_cast<char*>(&out));
		out.picture = block.raw(0x10); // these stay ids, although they are relocated
		out.reaction = block.raw(0x18);
		return true;
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::EMailPicture*) {
	return scalarDtp<dtp::EMailPicture>(record, address, 4);
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::IntermediateMesh*) {
	return convert<dtp::IntermediateMesh>(record, address, 8, [](const auto& block, auto& out, Blocks&) {
		out.m_type = block.word(0);
		uintptr_t model;
		if (!block.pointer(4, model)) return false;
		out.pRenderModel = reinterpret_cast<RenderMesh*>(model);
		return true;
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::Keycode*) {
	return convert<dtp::Keycode>(record, address, 8, [&](const auto& block, auto& out, Blocks& storage) {
		out.localized = block.word(0);
		if (!out.localized) return storage.string(record, block, 4, out.code);
		out.stridx_username = static_cast<uint16_t>(block.word(4));
		out.stridx_code = static_cast<uint16_t>(block.word(4) >> 16);
		return true;
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::ScaleformScreen*) {
	return convert<dtp::ScaleformScreen>(record, address, 0x98, [&](const auto& block, auto& out, Blocks& storage) {
		out.movie = block.word(0x94);
		return storage.string(record, block, 0, out.path);
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::Newspaper*) {
	return convert<dtp::Newspaper>(record, address, 0x1C, [&](const auto& block, auto& out, Blocks& storage) {
		auto images = [&](const SectionBlock& owner, uint32_t offset, uint32_t count, dtp::NewsImage *&result) {
			return array(record, owner, offset, count, 8, storage, result, [&](const SectionBlock& image, dtp::NewsImage& dst) {
				dst.texture = image.word(4);
				return storage.string(record, image, 0, dst.name);
			});
		};
		auto article = [](const SectionBlock& entry, dtp::NewsArticle& dst) {
			dst.stridx_headline = uint16_t(entry.word(0));
			dst.stridx_text = uint16_t(entry.word(0) >> 16);
			dst.hasCondition = uint8_t(entry.start[4]);
			dst.conditionType = entry.word(8);
			return true;
		};
		out.stridx_name = uint16_t(block.word(0));
		out.numMainArticles = block.raw(8);
		out.numSecondaryArticles = block.raw(0x10);
		out.numAds = block.raw(0x14);
		return array(record, block, 4, out.numMainArticles, 0x1C, storage, out.mainArticles,
				[&](const SectionBlock& entry, dtp::NewsMainArticle& dst) {
					dst.numImages = entry.raw(0x14);
					return article(entry, dst) && images(entry, 0x18, dst.numImages, dst.images);
				}) &&
			array(record, block, 0xC, out.numSecondaryArticles, 0x14, storage, out.secondaryArticles, article) &&
			images(block, 0x18, out.numAds, out.ads);
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::IReader*) {
	return convert<dtp::IReader>(record, address, 0x20, [](const auto& block, auto& out, Blocks&) {
		out.stridx_title = uint16_t(block.word(0) >> 16);
		out.stridx_text = uint16_t(block.word(8));
		return true;
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::GfxVideo*) {
	return convert<dtp::GfxVideo>(record, address, 0x1C, [&](const auto& block, auto& out, Blocks& storage) {
		out.numTracks = block.raw(0x10);
		out.numCues = block.raw(0x18);
		auto action = [&](const SectionBlock& entry, dtp::GfxVideoAction& dst) {
			dst.dwordC = entry.word(0xC);
			return storage.string(record, entry, 0, dst.action) && storage.string(record, entry, 4, dst.console) &&
				storage.string(record, entry, 8, dst.pc);
		};
		auto subtitle = [](const SectionBlock& entry, dtp::GfxVideoSubtitle& dst) {
			copyWords(entry, 0, sizeof(dst), reinterpret_cast<char*>(&dst));
			return true;
		};
		return storage.string(record, block, 0, out.directory) && storage.string(record, block, 4, out.path) &&
			storage.string(record, block, 8, out.fullPath) &&
			array(record, block, 0xC, out.numTracks, 0x28, storage, out.tracks,
				[&](const SectionBlock& entry, dtp::GfxVideoTrack& dst) {
					copyWords(entry, 0, 0xC, reinterpret_cast<char*>(&dst));
					copyWords(entry, 0x10, 0x20, reinterpret_cast<char*>(&dst.isSpeech));
					dst.numSubtitles = entry.raw(0x24);
					return array(record, entry, 0x20, dst.numSubtitles, 0xC, storage, dst.subtitles, subtitle);
				}) &&
			array(record, block, 0x14, out.numCues, 0x10, storage, out.cues,
				[&](const SectionBlock& entry, dtp::GfxVideoCue& dst) {
					copyWords(entry, 0, 8, reinterpret_cast<char*>(&dst));
					dst.numActions = entry.raw(0xC);
					return array(record, entry, 8, dst.numActions, 0x10, storage, dst.actions, action);
				});
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::InputMap*) {
	return convert<dtp::InputMap>(record, address, 0xC, [&](const auto& block, auto& out, Blocks& storage) {
		out.numInputs = block.raw(4);
		return storage.string(record, block, 0, out.name) &&
			array(record, block, 8, out.numInputs, 4, storage, out.inputs,
				[](const SectionBlock& entry, uint32_t& id) { id = entry.word(0); return true; });
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::HudGroups*) {
	return convert<dtp::HudGroups>(record, address, 8, [&](const auto& block, auto& out, Blocks& storage) {
		out.numGroups = block.raw(4);
		return array(record, block, 0, out.numGroups, 0x10, storage, out.groups, [&](const SectionBlock& entry, dtp::HudGroup& group) {
			group.id = entry.raw(0);
			group.flags = entry.raw(4);
			group.numEntries = entry.raw(0xC);
			return array(record, entry, 8, group.numEntries, 8, storage, group.entries, [&](const SectionBlock& place, dtp::HudEntry& item) {
				item.delay = place.raw(4);
				return array(record, place, 0, place.address(0) ? 1 : 0, 0xC, storage, item.movie, [&](const SectionBlock& reference, dtp::HudMovie& movie) {
					movie.type = reference.raw(0);
					movie.dword4 = reference.word(4);
					return movie.type || array(record, reference, 8, 1, 4, storage, movie.index,
						[](const SectionBlock& number, uint32_t& index) { index = number.word(0); return true; });
				});
			});
		});
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::Tutorial*) {
	return convert<dtp::Tutorial>(record, address, 0xC, [](const auto& block, auto& out, Blocks&) {
		copyWords(block, 0, sizeof(out), reinterpret_cast<char*>(&out));
		return true;
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::TvProgram*) {
	return convert<dtp::TvProgram>(record, address, 0xC, [&](const auto& block, auto& out, Blocks& storage) {
		out.one = block.word(0);
		out.numEntries = block.raw(4);
		return array(record, block, 8, out.numEntries, 8, storage, out.entries,
			[](const SectionBlock& entry, dtp::TvProgramEntry& value) {
				value.showDtpId = entry.word(0);
				value.dword4 = entry.word(4);
				return true;
			});
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::Scenario*) {
	return convert<dtp::Scenario>(record, address, 0x10, [&](const auto& block, auto& out, Blocks& storage) {
		out.scriptTypeId = block.word(0);
		out.count = block.raw(4);
		out.keepsState = block.word(0xC);
		return array(record, block, 8, out.count, 8, storage, out.units,
			[&](const SectionBlock& entry, dtp::ScenarioUnit& value) {
				value.unitId = uint16_t(entry.word(4));
				value.parentUnitId = uint16_t(entry.word(4) >> 16);
				return storage.string(record, entry, 0, value.name);
			});
	});
}

std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, dtp::TvShow*) {
	return convert<dtp::TvShow>(record, address, 0x10, [&](const auto& block, auto& out, Blocks& storage) {
		COPY_WORDS(dtp::TvShow, pad0, pad0, 0, 0xC);
		SectionBlock outer, middle, inner;
		uintptr_t target;
		if (!block.pointer(0xC, target)) return false;
		if (!target) return true;
		if (!outer.find(record, target, 1, 4) || !outer.pointer(0, target) ||
			!middle.find(record, target, 1, 8) || !middle.pointer(4, target) ||
			!inner.find(record, target, 1, 4)) return false;
		out.ptr = storage.allocate<dtp::TvShow::Dummy2>(1);
		out.ptr->ptr = storage.allocate<dtp::TvShow::Dummy1>(1);
		out.ptr->ptr->dword0 = middle.word(0);
		out.ptr->ptr->ptr = storage.allocate<dtp::TvShow::Dummy0>(1);
		out.ptr->ptr->ptr->soundPlexDtp = inner.word(0);
		return true;
	});
}

}
#endif
