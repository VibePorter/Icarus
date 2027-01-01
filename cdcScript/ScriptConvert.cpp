#include <cstddef>
#include <cstring>
#include <map>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include "ByteCodeEnum.h"
#include "ScriptConvert.h"
#include "cdcResource/SectionRecord.h"
#ifdef ICARUS_NATIVE_RESOURCES
#include "NativeInit.h"
#include "NativeValues.h"
#include "cdc/dtp/script/scriptsound.h"
#include "cdcSound/SoundConvert.h"
#endif

namespace cdc {
namespace {

// Serialized sizes
constexpr uint32_t headerBytes = 0x50, typeBytes = 0x0C, memberBytes = 0x14, prototypeBytes = 0x1C, functionBytes = 0x1C;
#ifndef ICARUS_NATIVE_RESOURCES
static_assert(sizeof(DataType) == typeBytes && sizeof(DataMember) == memberBytes && sizeof(Prototype) == prototypeBytes);
static_assert(sizeof(VTableArray) == 0x0C && offsetof(ScriptTypeStreamData, m_vtables) == 0x3C);
#endif

enum Kind { TYPE, COMPOUND, MEMBERS, PROTOTYPE, FUNCTION, VTABLE, CODE };

// Payload from some address up to the end of its section
struct View {
	const SectionRecord *record;
	uint32_t section, offset, size;
	const char *start;

	View from(uint32_t at) const { return {record, section, offset + at, size - at, start + at}; }
	bool fits(uint32_t at, uint32_t count, uint32_t stride) const {
		return (offset + at) % 4 == 0 && at <= size && count <= (size - at) / stride;
	}
	uint32_t raw(uint32_t at) const { return drm::word(start + at); }
	uint8_t byte(uint32_t at) const { return uint8_t(start[at]); }
	uint16_t half(uint32_t at) const { return uint16_t(byte(at) | byte(at + 1) << 8); }
	const SectionRecord::Slot *slot(uint32_t at) const { return record->get(section)->find(offset + at); }
	uintptr_t pointer(uint32_t at) const { return record->pointerField(section, offset + at).value_or(0); }
	// Resolved value if the word was relocated. An unresolved relocation has no meaningful value.
	uintptr_t word(uint32_t at) const {
		const auto *s = slot(at);
		return !s ? raw(at) : s->resolved ? s->value : 0;
	}
	// The word claims to be a pointer, but nothing relocates it
	bool strayPointer(uint32_t at) const { return !slot(at) && !pointer(at) && raw(at); }
};

class Converter {
	const ResolveSection *handler;
	NativeScripts& out;
	struct Payload { View view; const NativeScripts *converted; ScriptType *script; };
	std::map<uintptr_t, Payload> payloads; // of this DRM and its dependencies
	std::unordered_set<uintptr_t> types; // all script types among them
	std::unordered_map<ScriptType*, ScriptTypeStreamData*> loaded; // converted now
	struct Item { Kind kind; View from; void *to; };
	std::vector<Item> work;
#ifdef ICARUS_NATIVE_RESOURCES
	std::vector<DataMember*> nativeInitializers;
#endif

	const Payload *payloadOf(uintptr_t address) const {
		auto it = payloads.upper_bound(address);
		if (it == payloads.begin())
			return nullptr;
		--it;
		return address - it->first < it->second.view.size ? &it->second : nullptr;
	}
	bool find(uintptr_t address, View& view) const {
		const auto *payload = payloadOf(address);
		if (!payload)
			return false;
		view = payload->view.from(uint32_t(address - reinterpret_cast<uintptr_t>(payload->view.start)));
		return true;
	}

	static uint64_t key(uintptr_t address, Kind kind) { return uint64_t(address) << 3 | kind; }

	void *allocate(size_t bytes) {
		out.blocks.emplace_back(new uint64_t[bytes / 8 + 1]());
		return out.blocks.back().get();
	}

	// SArray keeps its length in the word before the first element
	template<class T> T *allocateArray(uint32_t count) {
		static_assert(alignof(T) <= 8);
		auto *first = static_cast<char*>(allocate(8 + size_t(count) * sizeof(T))) + 8;
		std::memcpy(first - 4, &count, 4);
		return reinterpret_cast<T*>(first);
	}

	bool array(uintptr_t address, uint32_t stride, View& elements, uint32_t& count) const {
		View view;
		if (address < 4 || !find(address - 4, view) || !view.fits(0, 1, 4))
			return false;
		count = view.raw(0);
		if (!view.fits(4, count, stride))
			return false;
		elements = view.from(4);
		return true;
	}

	// Every part is converted once. The work list bounds the stack and allows cycles.
	template<class T> bool node(Kind kind, uintptr_t address, T *&result) {
		result = nullptr;
		if (!address)
			return true;
		void *&known = out.nodes[key(address, kind)];
		if (!known) {
			// Reuse what was converted with the script that owns the address. Other scripts can
			// know the same address from a payload that was freed since. Arrays are found by
			// their length, because an empty one can end the section.
			const auto *payload = payloadOf(kind == MEMBERS || kind == CODE ? address - 4 : address);
			if (payload && payload->converted)
				if (auto it = payload->converted->nodes.find(key(address, kind)); it != payload->converted->nodes.end())
					known = it->second;
		}
		if (!known) {
			View view;
			uint32_t count = 0;
			if (kind == MEMBERS) {
				if (!array(address, memberBytes, view, count))
					return false;
				known = allocateArray<DataMember>(count);
			} else if (kind == CODE) {
				if (!array(address, 4, view, count))
					return false;
				known = allocateArray<uintptr_t>(count);
			} else {
				if (!find(address, view))
					return false;
				if (kind == VTABLE) {
					if (!view.fits(0, 1, 4) || !view.fits(4, view.half(0), 4))
						return false;
					// GetVFunction falls back to the first function, even if there is none
					const uint32_t slots = view.half(0) ? view.half(0) : 1;
					known = allocate(offsetof(VTable, funcs) + slots * sizeof(Function*));
				} else {
					const uint32_t bytes = kind == TYPE ? typeBytes : kind == COMPOUND ? 8 : kind == PROTOTYPE ? prototypeBytes : functionBytes;
					if (!view.fits(0, 1, bytes))
						return false;
					known = allocate(kind == TYPE ? sizeof(DataType) : kind == COMPOUND ? sizeof(DataType::Compound) :
						kind == PROTOTYPE ? sizeof(Prototype) : sizeof(Function));
				}
			}
			work.push_back({kind, view, known});
		}
		result = static_cast<T*>(known);
		return true;
	}

	bool script(const View& view, uint32_t at, ScriptType *&result) const {
		const uintptr_t value = view.pointer(at);
		result = reinterpret_cast<ScriptType*>(value);
		return (!value || types.count(value)) && !view.strayPointer(at);
	}

	bool string(const View& view, uint32_t at, uintptr_t& result) const {
		View text;
		result = view.pointer(at);
		return result ? find(result, text) && std::memchr(text.start, 0, text.size) : !view.strayPointer(at);
	}
	bool string(const View& view, uint32_t at, char *&result) const {
		uintptr_t value;
		const bool ok = string(view, at, value);
		result = reinterpret_cast<char*>(value);
		return ok;
	}

	bool convert(const View& view, DataType& type) {
		std::memcpy(static_cast<void*>(&type), view.start, 8);
		const bool compound = type.type & 0x80;
		switch (type.type & 15) {
		case DataType::NATIVE:
		case DataType::SCRIPT:
			return compound ? node(COMPOUND, view.pointer(8), type.m_compound) : script(view, 8, type.m_script);
		case DataType::ARRAY:
		case DataType::DYNARRAY:
			if (!compound)
				return node(TYPE, view.pointer(8), type.m_subType);
			break;
		}
		type.m_subType = reinterpret_cast<DataType*>(view.pointer(8)); // unknown layout, see NativeScripts
		return true;
	}

	bool convert(const View& view, DataMember& member) {
		if (!convert(view, member.m_type))
			return false;
		member.m_offset = view.half(0x0C);
		member.m_name = view.half(0x0E);
		View target;
		switch (member.m_type.type & 15) {
		case DataType::STRING:
			return string(view, 0x10, member.m_init);
		case DataType::NATIVE:
			member.m_init = view.pointer(0x10);
#ifdef ICARUS_NATIVE_RESOURCES
			if (member.m_init) nativeInitializers.push_back(&member);
#endif
			return member.m_init ? find(member.m_init, target) && target.fits(0, 1, 4) : !view.strayPointer(0x10);
		}
		member.m_init = view.word(0x10);
		return true;
	}

#ifdef ICARUS_NATIVE_RESOURCES
	bool initializer(const SectionRecord& record, DataMember& member, const char *name) {
		const std::string_view kind(name);
		const bool soundInit = kind == "sound", actionInit = kind == "action", musicInit = kind == "music", markerInit = kind == "modelmarker";
		const bool smartInit = kind == "smartscript", conversationInit = kind == "conversation";
		uint32_t bytes = 0; // plain numbers, which keep their layout
		if (const auto *layout = FindNativeValue(name)) {
			bytes = layout->recordBytes;
			if (!bytes) { // the value keeps its default
				member.m_init = 0;
				return true;
			}
		} else if (kind == "occupation")
			bytes = 4;
		else if (kind == "cinematic")
			bytes = 8;
		else if (kind == "actorsensor")
			bytes = 32;
		else if (kind == "clock")
			bytes = 12;
		else if (kind == "stickybool" || kind == "stickyint" || kind == "stickyfloat")
			bytes = 2;
		if (!soundInit && !actionInit && !musicInit && !markerInit && !smartInit && !bytes)
			return true;

		View reference;
		View value;
		if (!find(member.m_init, reference) || !reference.fits(0, 1, 4)) return false;
		const uintptr_t address = reference.pointer(0);
		if (!address || !find(address, value)) return false;
		const void *converted;
		if (soundInit) {
			if (!value.fits(0, 1, 12)) return false;
			auto sounds = std::make_shared<NativeSounds>();
			dtp::SoundPlex *plex;
			if (!sounds->convert(record, address, plex) || !plex) return false;
			auto *sound = static_cast<dtp::ScriptSound*>(allocate(sizeof(dtp::ScriptSound)));
			sound->m_plex = *plex;
			sound->m_endType = value.half(8);
			sound->m_refCount = value.half(10);
			converted = sound;
			out.sounds.push_back(std::move(sounds));
		} else if (actionInit) {
			if (!value.fits(0, 1, 4)) return false;
			auto *action = static_cast<NativeActionInit*>(allocate(sizeof(NativeActionInit)));
			if (const auto actionAddress = value.pointer(0)) {
				View target;
				uintptr_t text;
				if (!find(actionAddress, target)) {
					action->id = value.raw(0); // the file has the id in place of the pointer
				} else {
					if (!target.fits(0, 1, 4) || !string(target, 0, text)) return false;
					action->actionDtp = static_cast<NativeAction*>(allocate(sizeof(NativeAction)));
					action->actionDtp->name = reinterpret_cast<const char*>(text);
					View kinds;
					if (target.fits(0, 1, 0x10)) {
						action->actionDtp->kind = target.start[5];
						if (const uint32_t count = target.raw(8)) {
							if (!find(target.pointer(0xC), kinds) || !kinds.fits(0, count, 1)) return false;
							auto *copy = static_cast<uint8_t*>(allocate(count));
							std::memcpy(copy, kinds.start, count);
							action->actionDtp->numKinds = count;
							action->actionDtp->kinds = copy;
						}
					}
				}
			} else if (value.strayPointer(0)) {
				return false;
			}
			converted = action;
		} else if (markerInit) {
			if (!value.fits(0, 1, 16)) return false;
			auto *marker = static_cast<NativeMarkerInit*>(allocate(sizeof(NativeMarkerInit)));
			marker->type = value.half(0);
			marker->pad = value.half(2);
			marker->word4 = value.raw(4);
			marker->kind = value.raw(8);
			const uint32_t dataBytes = marker->kind == NativeMarkerInit::HOSTED ? 4 :
				marker->kind == NativeMarkerInit::ADDED ? sizeof(NativeMarkerPlace) : 0;
			if (dataBytes) {
				View target;
				if (!find(value.pointer(12), target) || !target.fits(0, 1, dataBytes)) return false;
				void *copy = allocate(dataBytes);
				std::memcpy(copy, target.start, dataBytes); // plain numbers
				marker->data = copy;
			}
			converted = marker;
		} else if (conversationInit) {
			if (!value.fits(0, 1, 8)) return false;
			auto *conversation = static_cast<NativeConversationInit*>(allocate(sizeof(NativeConversationInit)));
			conversation->kind = value.raw(0);
			if (const uintptr_t address = value.pointer(4)) {
				const uint32_t words = conversation->kind == NativeConversationInit::INSTANCE ? 1 : 2;
				View target;
				if (!find(address, target) || !target.fits(0, words, 4)) return false;
				auto *copy = static_cast<uint32_t*>(allocate(words * 4));
				for (uint32_t i = 0; i < words; i++)
					copy[i] = target.raw(i * 4);
				conversation->target = copy;
			} else if (value.strayPointer(4)) {
				return false;
			}
			converted = conversation;
		} else if (smartInit) { // see ReadSmartInit
			if (!value.fits(0, 1, 0x14)) return false;
			auto *smart = static_cast<NativeSmartInit*>(allocate(sizeof(NativeSmartInit)));
			View from = value.from(4);
			bool empty = false;
			if (!value.byte(0x10)) {
				const uintptr_t variable = value.pointer(0);
				empty = !variable;
				if (!variable && value.strayPointer(0)) return false;
				if (variable) {
					View target;
					if (!find(variable, target) || !target.fits(0, 1, 0x28)) return false;
					smart->variable = reinterpret_cast<uint8_t*>(variable);
					from = target.from(0x1C);
				}
			}
			if (!empty) {
				smart->type = from.byte(3);
				smart->readOnly = from.byte(8) & 1;
				const bool isBool = smart->type == NativeSmartInit::BOOL;
				if (isBool || smart->type == NativeSmartInit::INT || smart->type == NativeSmartInit::FLOAT ||
					smart->type == NativeSmartInit::OBJECT) {
					View number;
					if (const uintptr_t address = from.pointer(4)) {
						if (!find(address, number) || number.size < (isBool ? 1u : 4u)) return false;
						smart->value = isBool ? number.byte(0) != 0 : number.raw(0);
						if (smart->type == NativeSmartInit::OBJECT) {
							if (number.size < 8) return false;
							smart->hasParameters = number.raw(4) != 0;
						}
					} else if (from.strayPointer(4)) {
						return false;
					}
				}
			}
			converted = smart;
		} else if (musicInit) {
			uintptr_t text;
			if (!value.fits(0, 1, 8) || !string(value, 0, text)) return false;
			auto *music = static_cast<NativeMusicInit*>(allocate(sizeof(NativeMusicInit)));
			music->name = reinterpret_cast<const char*>(text);
			music->slotIndex = static_cast<uint32_t>(value.word(4));
			converted = music;
		} else {
			if (value.size < bytes) return false;
			auto *scalars = static_cast<char*>(allocate(bytes));
			std::memcpy(scalars, value.start, bytes);
			for (uint32_t i = 0; i + 4 <= bytes; i += 4) // some are references to other sections
				if (value.slot(i)) drm::storeSlot(scalars + i, uint32_t(value.word(i)));
			converted = scalars;
		}
		auto *slot = allocate(sizeof(void*));
		std::memcpy(slot, &converted, sizeof(converted));
		member.m_init = reinterpret_cast<uintptr_t>(slot);
		return true;
	}
#endif

	// Calls to a certain parent refer to the VTableArray inside its header.
	bool vtables(const View& view, uint32_t at, uintptr_t& result) const {
		const uintptr_t address = view.pointer(at);
		const auto *payload = payloadOf(address);
		result = 0;
		if (!address)
			return !view.strayPointer(at);
		if (!payload || !payload->script || address - reinterpret_cast<uintptr_t>(payload->view.start) != 0x3C)
			return false;
		auto it = loaded.find(payload->script);
		auto *data = it != loaded.end() ? it->second : payload->script->blob;
		result = data ? reinterpret_cast<uintptr_t>(&data->m_vtables) : 0;
		return data != nullptr;
	}

	// Operands follow their instruction and are never executed themselves.
	bool convertCode(const View& view, uintptr_t *code) {
		const uint32_t count = reinterpret_cast<uint32_t*>(code)[-1];
		for (uint32_t i = 0; i < count; i++) {
			code[i] = view.word(i * 4);
			if (view.slot(i * 4))
				continue; // not an instruction, but an operand missing from the list below
			const uint32_t op = view.raw(i * 4) >> 24;
			uint32_t operands = 0;
			switch (op) {
			case SCMD_CALL2: case SCMD_SSEQ2: case SCMD_PSEQ2:
				operands = 2;
				break;
			case SCMD_PUSH: case SCMD_PUSHC:
			case SCMD_MOVEU: case SCMD_MOVET: case SCMD_MOVEAU: case SCMD_MOVEAT:
			case SCMD_CALLU: case SCMD_CALL1: case SCMD_CALL3: case SCMD_CALL4: case SCMD_CALL5:
			case SCMD_SSEQU: case SCMD_SSEQ1: case SCMD_SSEQ3: case SCMD_SSEQ4: case SCMD_SSEQ5:
			case SCMD_PSEQU: case SCMD_PSEQ1: case SCMD_PSEQ3: case SCMD_PSEQ4: case SCMD_PSEQ5:
			case SCMD_START: case SCMD_ISTYPE: case SCMD_NEW:
				operands = 1;
				break;
			}
			if (operands > count - i - 1)
				return false;
			if (operands == 2) {
				++i;
				if (!vtables(view, i * 4, code[i]))
					return false;
			}
			if (!operands)
				continue;
			++i;
			const uint32_t at = i * 4;
			// CALLU may carry an unrelocated binding value. Keep it
			// distinguishable from aligned Function pointers on x64.
			if (op == SCMD_CALLU && view.strayPointer(at)) {
				code[i] = sizeof(uintptr_t) > 4 ? (uint64_t(view.raw(at)) << 1) | 1 : view.raw(at);
				continue;
			}
			switch (op) {
			case SCMD_PUSH: case SCMD_MOVET: case SCMD_MOVEAT:
				code[i] = view.word(at);
				break;
			case SCMD_PUSHC:
				if (!string(view, at, code[i]))
					return false;
				break;
			case SCMD_ISTYPE: case SCMD_NEW: case SCMD_MOVEU: case SCMD_MOVEAU: {
				ScriptType *type;
				if (!script(view, at, type))
					return false;
				code[i] = reinterpret_cast<uintptr_t>(type);
				break;
			}
			case SCMD_CALL2: case SCMD_SSEQ2: case SCMD_PSEQ2:
			case SCMD_CALL3: case SCMD_SSEQ3: case SCMD_PSEQ3:
			case SCMD_CALL5: case SCMD_SSEQ5: case SCMD_PSEQ5: {
				Prototype *prototype;
				if (view.strayPointer(at) || !node(PROTOTYPE, view.pointer(at), prototype))
					return false;
				code[i] = reinterpret_cast<uintptr_t>(prototype);
				break;
			}
			default: {
				Function *function;
				if (view.strayPointer(at) || !node(FUNCTION, view.pointer(at), function))
					return false;
				code[i] = reinterpret_cast<uintptr_t>(function);
			}
			}
		}
		return true;
	}

	bool convert(const Item& item) {
		const View& view = item.from;
		switch (item.kind) {
		case TYPE:
			return convert(view, *static_cast<DataType*>(item.to));
		case COMPOUND: {
			auto& compound = *static_cast<DataType::Compound*>(item.to);
			return script(view, 0, compound.m_script) && node(TYPE, view.pointer(4), compound.m_subType);
		}
		case MEMBERS: {
			SArray<DataMember> members {static_cast<DataMember*>(item.to)};
			for (uint32_t i = 0; i < members.size(); i++)
				if (!convert(view.from(i * memberBytes), members[i]))
					return false;
			return true;
		}
		case PROTOTYPE: {
			auto& p = *static_cast<Prototype*>(item.to);
			p.flags4 = view.byte(4);
			p.callType = view.byte(5);
			p.vtIndex = view.half(6);
			p.id8 = view.half(8);
			p.idA = view.half(0x0A);
			return script(view, 0, p.scriptType) && node(MEMBERS, view.pointer(0x0C), p.args.m_ptr) &&
				convert(view.from(0x10), p.returnType);
		}
		case FUNCTION: {
			auto& f = *static_cast<Function*>(item.to);
			f.flags = view.byte(4);
			f.field5 = view.byte(5);
			f.m_localSize = view.half(6);
			f.field8 = view.half(8);
			f.m_stackSize = view.half(0x0A);
			f.padding10 = view.raw(0x10);
			f.nativeFunc = nullptr; // set by NativeScriptType::InitFunction
			return node(PROTOTYPE, view.pointer(0), f.prototype) && node(MEMBERS, view.pointer(0x0C), f.m_locals.m_ptr) &&
				node(CODE, view.pointer(0x18), f.m_scriptFunc.m_ptr);
		}
		case VTABLE: {
			auto& table = *static_cast<VTable*>(item.to);
			table.size = view.half(0);
			for (uint32_t i = 0; i < table.size; i++)
				if (!node(FUNCTION, view.pointer(4 + i * 4), table.funcs[i]))
					return false;
			return true;
		}
		case CODE:
			return convertCode(view, static_cast<uintptr_t*>(item.to));
		}
		return false;
	}

	bool convertHeader(const View& view, ScriptTypeStreamData& data) {
		std::memcpy(static_cast<void*>(&data), view.start, 0x0C);
		// Unknown fields. Relocated ones cannot be represented here.
		data.m_instanceSize = view.half(0x1C);
		for (uint32_t i = 0x1E; i < 0x2C; i++)
			data.padding[i - 0x1E] = view.slot(i & ~3) ? 0 : view.byte(i);
		data.padding30 = view.slot(0x30) ? 0 : view.raw(0x30);
		data.m_depth = view.half(0x4C);
		data.m_packageName = view.half(0x4E);
		if (!string(view, 0x0C, data.m_nativeScriptPackageName) || !string(view, 0x10, data.m_nativeScriptName) ||
			!script(view, 0x14, data.m_scriptType) || !script(view, 0x18, data.m_superScriptType) ||
			!node(MEMBERS, view.pointer(0x2C), data.m_members.m_ptr) ||
			!node(PROTOTYPE, view.pointer(0x34), data.m_prototypes))
			return false;

		VTableArray& tables = data.m_vtables;
		tables.size = view.half(0x3C);
		tables.numStateFunctions = view.byte(0x3E);
		tables.field_3 = view.byte(0x3F);
		if (tables.numStateFunctions) {
			View entries;
			if (!find(view.pointer(0x40), entries) || !entries.fits(0, tables.numStateFunctions, 4))
				return false;
			tables.stateFunctions = static_cast<Function**>(allocate(tables.numStateFunctions * sizeof(Function*)));
			for (uint32_t i = 0; i < tables.numStateFunctions; i++)
				if (!node(FUNCTION, entries.pointer(i * 4), tables.stateFunctions[i]))
					return false;
		}
		if (tables.size) {
			View entries;
			if (!find(view.pointer(0x44), entries) || !entries.fits(0, tables.size, 4))
				return false;
			tables.table = static_cast<VTable**>(allocate(tables.size * sizeof(VTable*)));
			for (uint32_t i = 0; i < tables.size; i++)
				if (!node(VTABLE, entries.pointer(i * 4), tables.table[i]))
					return false;
		}

		if (const uintptr_t imports = view.pointer(0x48)) {
			View entries;
			uint32_t count;
			if (!array(imports, 4, entries, count))
				return false;
			data.scriptTypeImports.m_ptr = allocateArray<ScriptType*>(count);
			for (uint32_t i = 0; i < count; i++)
				if (!script(entries, i * 4, data.scriptTypeImports[i]))
					return false;
		}
		return true;
	}

	// Functions of a script are one array. References must reach its elements, so
	// they are registered before anything is followed.
	bool addFunctions(const View& view, ScriptTypeStreamData& data) {
		const uintptr_t address = view.pointer(0x38);
		if (!address)
			return true;
		View elements;
		uint32_t count;
		if (!array(address, functionBytes, elements, count))
			return false;
		data.m_functions.m_ptr = allocateArray<Function>(count);
		for (uint32_t i = 0; i < count; i++) {
			const View from = elements.from(i * functionBytes);
			// Two scripts cannot share functions, since each has its own array
			if (!out.nodes.emplace(key(reinterpret_cast<uintptr_t>(from.start), FUNCTION), &data.m_functions[i]).second)
				return false;
			work.push_back({FUNCTION, from, &data.m_functions[i]});
		}
		return true;
	}

public:
	Converter(const SectionRecord& record, const ResolveSection *handler, NativeScripts& out) : handler(handler), out(out) {
		record.forEach([&](const SectionRecord& owner, uint32_t section, const SectionRecord::Entry& entry) {
			auto *start = static_cast<const char*>(entry.base());
			uint32_t size = entry.size;
			const NativeScripts *converted = nullptr;
			ScriptType *type = nullptr;
			if (entry.handler == handler) {
				type = static_cast<ScriptType*>(entry.wrapped());
				types.insert(reinterpret_cast<uintptr_t>(type));
				// The entry has the requested size, which can differ for a cached script
				if (size > type->size)
					size = type->size;
#ifdef ICARUS_NATIVE_RESOURCES
				converted = type->native.get();
#endif
			}
			if (start && size)
				payloads.emplace(reinterpret_cast<uintptr_t>(start), Payload{View{&owner, section, 0, size, start}, converted, type});
		});
	}

	bool run(const SectionRecord& record) {
		std::vector<View> headers;
		for (uint32_t i = 0; i < record.size(); i++) {
			const auto *entry = record.get(i);
			if (!entry || entry->handler != handler || !entry->fresh)
				continue;
			View view;
			if (!find(reinterpret_cast<uintptr_t>(entry->base()), view) || !view.fits(0, 1, headerBytes))
				return false;
			auto *data = static_cast<ScriptTypeStreamData*>(allocate(sizeof(ScriptTypeStreamData)));
			auto *type = static_cast<ScriptType*>(entry->wrapped());
			headers.push_back(view);
			out.scripts.push_back({type, data});
			loaded[type] = data;
			if (!addFunctions(view, *data))
				return false;
		}
		for (size_t i = 0; i < headers.size(); i++)
			if (!convertHeader(headers[i], *out.scripts[i].data))
				return false;
		while (!work.empty()) {
			const Item item = work.back();
			work.pop_back();
			if (!convert(item))
				return false;
		}
		// A script cannot be its own ancestor. Loops over ancestors would never end.
		for (const auto& script : out.scripts) {
			size_t steps = 0;
			for (auto it = loaded.find(script.data->m_superScriptType); it != loaded.end(); it = loaded.find(it->second->m_superScriptType))
				if (++steps > loaded.size())
					return false;
		}
#ifdef ICARUS_NATIVE_RESOURCES
		for (auto *member : nativeInitializers) {
			auto& type = member->m_type;
			if ((type.type & 0x80) && !type.m_compound) continue;
			for (auto *script = type.GetScriptType(); script; ) {
				auto it = loaded.find(script);
				const auto *data = it != loaded.end() ? it->second : script->blob;
				if (!data) break;
				if (const char *name = data->m_nativeScriptName) {
					if (!initializer(record, *member, name)) member->m_init = 0;
					break;
				}
				script = data->m_superScriptType;
			}
		}
#endif
		return true;
	}
};

}

std::shared_ptr<NativeScripts> convertScripts(const SectionRecord& record, const ResolveSection *handler) {
	auto out = std::make_shared<NativeScripts>();
	if (!Converter(record, handler, *out).run(record))
		return nullptr;
	return out;
}

}
