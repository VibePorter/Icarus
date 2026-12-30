#include <string>
#include "config.h"
#include "cdc/dtp/script/scriptsound.h"
#include "cdcLocale/localstr.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcResource/DRMIndex.h"
#include "cdcResource/DTPTypes.h"
#include "cdcScript/ByteCodeEnum.h"
#include "cdcScript/DataType.h"
#include "cdcScript/Decompiler.h"
#include "cdcScript/NativeInit.h"
#include "cdcScript/ScriptDataCursor.h"
#include "cdcScript/ScriptType.h"
#include "cdcSound/SoundPlex.h"
#include "cdcSound/srmusic.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/stream.h"
#include "game/DX3Player.h"
#include "game/ObjectiveManager.h"
#include "game/dtp/objecttypes/globaldatabase.h"
#include "game/dtp/pickup.h"
#include "UIActions.h"

#if ENABLE_IMGUI
#include "imgui/imgui.h"
#endif

using namespace cdc;

extern GlobalDatabase *globalDatabase;

// derive name from dtp path
static const char *derivedName(ScriptType *ty) {
	if (!ty->derivedName.empty())
		return ty->derivedName.c_str();
	if (ty->sectionId != 0) {
		if (const char *path = ty->sectionId ? DTPDataSection::GetName(ty->sectionId) : nullptr) {
			std::string base = path;
			size_t slash = base.find_last_of("/\\"); // no strpbrk or strrchrs
			if (slash != std::string::npos)
				base = base.substr(slash + 1);
			size_t dot = base.rfind('.');
			if (dot != std::string::npos)
				base = base.substr(0, dot);
			for (char& c : base)
				if (c == ' ' || c == '\t')
					c = '_';
			ty->derivedName = base;
			if (!base.empty())
				return ty->derivedName.c_str();
			ty->sectionId = 0; // don't retry
		}
	}
	return nullptr;
}

static const char* nameof(ScriptType *ty) {
	if (!ty)
		return "(null)";
	else if (ty->blob->m_nativeScriptName)
		return ty->blob->m_nativeScriptName;
	else if (const char *name = derivedName(ty))
		return name;
	else
		return "Unknown";
}

#if ENABLE_IMGUI
static void Type(UIActions& uiact, DataType *dt) {
	if (!dt) {
		ImGui::Text("(null)");
		return;
	}
	const char *simple = nullptr;
	switch (dt->type & 15) {
		case DataType::DTVOID:   simple = "void"; break;
		case DataType::BOOL:     simple = "bool"; break;
		case DataType::INT:      simple = "int"; break;
		case DataType::FLOAT:    simple = "float"; break;
		case DataType::STRING:   simple = "string"; break;
		case DataType::STATE:    simple = "state"; break;
		case DataType::ARRAY:    simple = "array(TODO)"; break;
		case DataType::DYNARRAY: simple = "dynarray(TODO)"; break;
		case DataType::MAP:      simple = "map(TODO)"; break;
		case DataType::UNKNOWN:  simple = "unknown"; break;
		case DataType::STRUCT:   simple = "struct(TODO)"; break;
		case DataType::STRUCT_REF: simple = "structref(TODO)"; break;
		case DataType::ENUM:     simple = "enum(TODO)"; break;
		case DataType::NTENUM:   simple = "ntenum(TODO)"; break;

		case DataType::NATIVE:
		case DataType::SCRIPT:
		{
			ImGui::PushID((void*)dt);
			if (dt->m_script == nullptr)
				ImGui::Text("(null)");
			else if (dt->type & 0x80) {
				// A<B>
				auto *cty = dt->m_compound;
				auto *ty = cty->m_script;
				auto *sdt = cty->m_subType;
				if (ImGui::SmallButton(nameof(ty)))
					uiact.select(ty);
				ImGui::SameLine(0.f, 0.f);
				ImGui::Text("<");
				ImGui::SameLine(0.f, 0.f);
				Type(uiact, sdt);
				ImGui::SameLine(0.f, 0.f);
				ImGui::Text(">");
			} else {
				// A
				auto *ty = dt->m_script;
				if (ImGui::SmallButton(nameof(ty)))
					uiact.select(ty);
			}
			ImGui::PopID();
			return;
		}
	}
	ImGui::Text("%s", simple);
}

static void InitNative(UIActions& uiact, ScriptType *ty, void *init_) {
	if (!ty) return;
	ty = ty->getClosestNativeAncestor();
	if (!ty) {
		ImGui::Text("[ERROR: not a native type]");
		return;
	}

	ImGui::PushID(init_);

	const char *ntyname = ty->blob->m_nativeScriptName;

	ObjectiveManager& objectiveManager = *PlayerPair::s_pair->getPlayer0()->objectiveManager;

	if (strcmp(ntyname, "objective") == 0) {
		struct ObjectiveInit { uint32_t objectiveId; };
		auto *init = *(ObjectiveInit**)init_;
		ImGui::Text("objective %d/0x%x", init->objectiveId, init->objectiveId);
		if (Objective *o = objectiveManager.getObjective(init->objectiveId)) {
			ImGui::SameLine(0.f, 0.f);
			ImGui::TextDisabled(" /* %s */", o->getName());
		}

	} else if (strcmp(ntyname, "mission") == 0) {
		struct MissionInit { uint32_t missionId; };
		auto *init = *(MissionInit**)init_;
		ImGui::Text("mission %d/%x", init->missionId, init->missionId);
		if (Mission *m = objectiveManager.getMission(init->missionId)) {
			ImGui::SameLine(0.f, 0.f);
			ImGui::TextDisabled(" /* %s */", m->getName());
		}

	} else if (strcmp(ntyname, "scenarioref") == 0) {
		struct ScenarioRef { uint32_t scenarioId; };
		auto *init = *(ScenarioRef**)init_;
		ImGui::Text("scenario %d/0x%x", init->scenarioId, init->scenarioId);

	} else if (strcmp(ntyname, "instanceref") == 0) {
		struct InstanceRefInit { uint32_t id; };
		auto *init = *(InstanceRefInit**)init_;
		ImGui::Text("instance %d/0x%x", init->id, init->id);
		auto& map = InstanceManager::gInstanceIntroUniqueIDHashMap;
		if (auto it = map.find(init->id); it != map.end()) {
			ImGui::SameLine();
			if (ImGui::SmallButton("inspect")) {
				uiact.select(it->second);
			}
		}

	} else if (strcmp(ntyname, "uberobjectevent") == 0 || strcmp(ntyname, "uberobjectcommand") == 0) {
		struct UberObjectEventOrCommandInit { uint16_t objListIndex; uint32_t index; };
		auto *init = *(UberObjectEventOrCommandInit**)init_;
		ImGui::Text("{object %s, %x}", objectName(init->objListIndex), init->index);

	} else if (
		strcmp(ntyname, "stickybool") == 0 ||
		strcmp(ntyname, "stickyfloat") == 0 ||
		strcmp(ntyname, "stickyint") == 0
	) {
		struct StickyInit { uint16_t varName; };
		auto *init = *(StickyInit**)init_;
		ImGui::Text("{ 0x%x }", init->varName);

	} else if (strcmp(ntyname, "unitref") == 0) {
		struct UnitRefInit { uint16_t unitId; };
		auto *init = *(UnitRefInit**)init_;
		ImGui::Text("unit %s", unitNameById(init->unitId));

	} else if (strcmp(ntyname, "sound") == 0) {
		auto *init = *(dtp::ScriptSound**)init_;
		if (ImGui::SmallButton("Play")) {
			SOUND_StartPaused(&init->m_plex, 0.0f);
		}
		uiact.origin((void*)init);

	} else if (strcmp(ntyname, "action") == 0) {
		auto *init = *static_cast<NativeActionInit**>(init_);
		ImGui::Text("action %s", init->actionDtp ? init->actionDtp->name : nullptr);
		uiact.origin(init->actionDtp);

	} else if (strcmp(ntyname, "goal") == 0) {
		struct GoalInit { uint32_t goalIndex; };
		auto *init = *(GoalInit**)init_;
		if (globalDatabase) {
			auto& goal = globalDatabase->goals[init->goalIndex];
			ImGui::Text("goal %s", goal.name);
			uiact.origin(&goal);
		} else {
			ImGui::Text("goal %d", init->goalIndex);
		}

	} else if (strcmp(ntyname, "barkevent") == 0) {
		struct BarkEventInit { uint32_t barkEvent; };
		auto *init = *(BarkEventInit**)init_;
		if (globalDatabase) {
			ImGui::Text("barkevent %s", globalDatabase->barkEvents[init->barkEvent]);
		} else {
			ImGui::Text("barkevent %d", init->barkEvent);
		}

	} else if (strcmp(ntyname, "music") == 0) {
		auto *init = *static_cast<NativeMusicInit**>(init_);
		ImGui::Text("%s in slot %d", init->name, init->slotIndex);
		ImGui::SameLine();
		if (ImGui::SmallButton("play"))
			SRMUSIC_LoadMusic(init->slotIndex, init->name, 0, 0);

	} else if (strcmp(ntyname, "inventoryitem") == 0 ||
	           strcmp(ntyname, "pickup") == 0)
	{
		struct InventoryItemInit { uint32_t pickupId; };
		auto *init = *(InventoryItemInit**)init_;
		ImGui::Text("pickup %x", init->pickupId);
		uiact.origin(init);
		if (auto *pickup = cdc::getDtp<dtp::Pickup>(init->pickupId))
		{
			ImGui::SameLine();
			ImGui::TextDisabled("/* %s */", localstr_get(pickup->nameStringIndex));
			uiact.origin(pickup);
		}

	} else if (strcmp(ntyname, "occupation") == 0 ||
	           strcmp(ntyname, "sequencergraph") == 0)
	{
		struct GenericDTPBasedInit { uint32_t dtpId; };
		auto *init = *(GenericDTPBasedInit**)init_;
		ImGui::Text("todo(%s,", ntyname);
		uiact.origin(init_);
		ImGui::SameLine();
		ImGui::Text("dtp %x", init->dtpId);
		uiact.origin(DTPDataSection::getPointer(init->dtpId));
		ImGui::SameLine(0.f, 0.f);
		ImGui::Text(")");

	} else {
		ImGui::Text("todo(%s)", ntyname);
		uiact.origin(init_);
	}

	ImGui::PopID();
}

static void Init(UIActions& uiact, DataMember *member) {
	if (!member)
		return;

	ImGui::SameLine();

	uintptr_t init = member->m_init;
	switch (member->m_type.type & 15) {
	case DataType::DTVOID:
		ImGui::Text("= (void)0");
		break;

	case DataType::BOOL:
		ImGui::TextUnformatted(bool(init & 0xff) ? "= true" : "= false");
		break;

	case DataType::INT:
		ImGui::Text("= %d", int32_t(init));
		break;

	case DataType::FLOAT: {
		float f; memcpy(&f, &init, 4);
		ImGui::Text("= %f", f);
		break;
	}
	case DataType::STRING:
		ImGui::Text("= \"%s\"", (const char*)init);
		break;

	case DataType::STATE:
		ImGui::Text("= state %d", int32_t(init));
		break;

	case DataType::ARRAY:
	case DataType::DYNARRAY:
	case DataType::MAP:
	case DataType::UNKNOWN:
		goto todo;

	case DataType::NATIVE:
		if (init) {
			ImGui::Text("=");
			ImGui::SameLine();
			InitNative(uiact, member->m_type.GetScriptType(), (void*)init);
		}
		break;

	case DataType::SCRIPT:
	case DataType::STRUCT:
	case DataType::STRUCT_REF:
	case DataType::ENUM:
	case DataType::NTENUM:
		goto todo;

	todo:
		ImGui::Text("= todo(%d)", member->m_type.type & 15);
		break;
	}
}

static uint32_t scanFunctionIndex(Function *fn) { // FIXME: no linear scan
	Prototype *prototype = fn->prototype;
	ScriptType *ty = prototype->scriptType;
	uint32_t numFunctions = ty->blob->m_functions.size();
	for (uint32_t i=0; i<numFunctions; i++) {
		Function *fn2 = &ty->blob->m_functions[i];
		if (fn == fn2)
			return i;
	}
	return 9999;
}

static uint32_t scanPrototypeIndex(Prototype *pt) { // FIXME: no linear scan
	ScriptType *ty = pt->scriptType;
	uint32_t numFunctions = ty && ty->blob->m_functions ? ty->blob->m_functions.size() : 0;
	for (uint32_t i=0; i<numFunctions; i++)
		if (ty->blob->m_functions[i].prototype == pt)
			return i;
	return 9999;
}

void Signature(UIActions& uiact, uint32_t i, Prototype *pt, void *origin, ScriptType *impliedThisType);

static void FunctionOperand(UIActions& uiact, uintptr_t word, ScriptType *impliedThisType) {
	ImGui::SameLine();
	if (auto *func = (Function*)word)
		Signature(uiact, scanFunctionIndex(func), func->prototype, (void*)func, impliedThisType);
	else
		ImGui::Text("(null)");
}

static void PrototypeOperand(UIActions& uiact, uintptr_t word, ScriptType *impliedThisType) {
	ImGui::SameLine();
	if (auto *pt = (Prototype*)word)
		Signature(uiact, scanPrototypeIndex(pt), pt, (void*)pt, impliedThisType);
	else
		ImGui::Text("(null)");
}

static void ByteCode(UIActions& uiact, uintptr_t *begin, uintptr_t *end) {
	ScriptType *thisType = nullptr; // TODO
	uintptr_t *cursor = begin;
	while (cursor < end) {
		uint32_t instruction = uint32_t(*cursor);
		uint32_t op = instruction >> 24;
		uint32_t zx = instruction & 0xffffff; // 24 bits zero-extended
		int32_t sx = int32_t(zx << 8) >> 8; // 24 bits sign-extended
		const char *name = op < SCMD_NUM_BYTECODE ? opcodeNames[op] : "INVALID";
		ImGui::TextDisabled("%04x: %08x %-7s", int(cursor-begin), instruction, name);
		cursor++;

		switch (op) {
		case SCMD_PUSH: // 0x2
		{
			uint32_t word = uint32_t(*cursor++);
			float f; memcpy(&f, &word, 4);
			float a = f < 0.f ? -f : f;
			ImGui::SameLine();
			if (a >= 1e-4f && a < 1e7f)
				ImGui::Text("%d /* %f */", (int32_t)word, f);
			else
				ImGui::Text("%d", (int32_t)word);
			break;
		}
		case SCMD_PUSHI: // 0x3
			ImGui::SameLine();
			ImGui::Text("%d", sx);
			break;
		case SCMD_PUSHI8: // 0x4, used for bools
			ImGui::SameLine();
			ImGui::Text("%d", zx & 0xff);
			break;
		case SCMD_PUSHC: // 0x5
		{
			const char *str = (const char*)*cursor++;
			ImGui::SameLine();
			ImGui::Text("\"%s\"", str);
			break;
		}
		case SCMD_PUSHL8: // 0x6
		case SCMD_PUSHL16: // 0x7
		case SCMD_PUSHL32: // 0x8
		case SCMD_PUSHLA: // 0x9
		case SCMD_PUSHLR: //0xA
			ImGui::SameLine();
			ImGui::Text("local_%x", zx);
			break;

		case SCMD_PUSHS8: // 0xC
		case SCMD_PUSHS16: // 0xD
		case SCMD_PUSHS32: // 0xE
		case SCMD_PUSHSA: // 0xF
		case SCMD_PUSHSR: //0x10
			ImGui::SameLine();
			ImGui::Text("field_%x", zx);
			break;

		case SCMD_MOVEU: // 0x34
		case SCMD_MOVET: // 0x35
		case SCMD_MOVEAU: // 0x3B
		case SCMD_MOVEAT: // 0x3C
			ImGui::SameLine();
			ImGui::TextDisabled("%08x", uint32_t(*cursor++));
			break;

		case SCMD_JMP: // 0x63
		case SCMD_JMPF: // 0x64
			ImGui::SameLine();
			ImGui::Text("-> %04x", uint32_t(cursor - begin + sx));
			break;

		case SCMD_CALLU: {
			const uintptr_t word = *cursor++;
			bool binding = false;
			uint32_t value = static_cast<uint32_t>(word);
#ifdef ICARUS_NATIVE_RESOURCES
			binding = (word & 1) != 0;
			if (binding) value = static_cast<uint32_t>(word >> 1);
#else
			// Real function pointers fall inside a loaded script payload.
			cdc::DRMSectionHeader *header;
			ptrdiff_t offset;
			LoadedSection *section;
			binding = word && (!locate(reinterpret_cast<void*>(word), header, offset, &section) ||
				header->type != 8 || section->size == UINT32_MAX || section->size < sizeof(Function) ||
				static_cast<size_t>(offset) > section->size - sizeof(Function));
#endif
			if (binding) {
				ImGui::SameLine();
				ImGui::Text("binding %08x", value);
			} else {
				FunctionOperand(uiact, word, thisType);
			}
			break;
		}
		case SCMD_CALL1: case SCMD_CALL4: // 0x66, 0x69
		case SCMD_SSEQU: case SCMD_SSEQ1: case SCMD_SSEQ4: // 0x6B, 0x6C, 0x6F
		case SCMD_PSEQU: case SCMD_PSEQ1: case SCMD_PSEQ4: // 0x71, 0x72, 0x75
		case SCMD_START: // 0x77
			FunctionOperand(uiact, *cursor++, thisType);
			break;

		case SCMD_CALL2: // 0x67
		case SCMD_SSEQ2: // 0x6D
		case SCMD_PSEQ2: // 0x73
			cursor++; // call specific super class?
			PrototypeOperand(uiact, *cursor++, thisType);
			break;

		case SCMD_CALL3: case SCMD_CALL5: // 0x68, 0x6A
		case SCMD_SSEQ3: case SCMD_SSEQ5: // 0x6E, 0x70
		case SCMD_PSEQ3: case SCMD_PSEQ5: // 0x74, 0x76
			PrototypeOperand(uiact, *cursor++, thisType);
			break;

		case SCMD_TSSTART: // 0x78
		case SCMD_TPSTART: // 0x79
			ImGui::SameLine();
			ImGui::Text("-> %04x", uint32_t(cursor - begin + zx));
			break;

		case SCMD_ISTYPE: // 0x7E
		case SCMD_NEW: // 0x7F
		{
			auto *ty = (ScriptType*)*cursor++;
			ImGui::SameLine();
			ImGui::PushID(cursor);
			if (ImGui::SmallButton(nameof(ty)))
				uiact.select(ty);
			ImGui::PopID();
			break;
		}

		default: break;
		}
	}
}

void Signature(UIActions& uiact, uint32_t i, Prototype *pt, void *origin, ScriptType *impliedThisType) {
	Type(uiact, &pt->returnType);
	ImGui::SameLine();
	if (pt->scriptType != impliedThisType) {
		ImGui::Text("%s::method_%d(", nameof(pt->scriptType), i);
	} else {
		ImGui::Text("method_%d(", i);
	}
	uiact.origin(origin);
	uint32_t numArgs = pt->GetNumArgs();
	for (uint32_t j=0; j<numArgs; j++) {
		if (j) {
			ImGui::SameLine(0.f, 0.f);
			ImGui::Text(",");
		}
		DataMember *m = &pt->args[j];
		ImGui::SameLine();
		Type(uiact, &m->m_type);
		ImGui::SameLine();
		ImGui::Text("arg_%x", m->m_offset);
	}
	ImGui::SameLine();
	ImGui::Text(")");
}

#endif

void Decompile(UIActions& uiact, ScriptType& ty) {
#if ENABLE_IMGUI
	{
		const char *path = nullptr;
		cdc::DRMSectionHeader *header = nullptr;
		ptrdiff_t offset;
		if (locate(&ty, header, offset))
			path = DTPDataSection::GetName(header->id);
		if (path)
			ImGui::TextDisabled("// %s", path);
	}
	ImGui::Text("class %s", nameof(&ty));
	ImGui::SameLine();
	if (auto parentTy = ty.getParentType()) {
		ImGui::Text(":");
		ImGui::SameLine();
		if (ImGui::SmallButton(nameof(parentTy))) {
			uiact.select(parentTy);
		}
		ImGui::SameLine();
	}
	ImGui::Text("{");
	ImGui::Indent();
	if (false) {
		if (ty.blob->m_members) {
			uint32_t numMembers = ty.blob->m_members.size();
			for (uint32_t i=0; i<numMembers; i++) {
				DataMember *m = &ty.blob->m_members[i];
				Type(uiact, &m->m_type);
				ImGui::SameLine();
				ImGui::Text("field_%x", m->m_offset);
				Init(uiact, m);
				ImGui::SameLine(0.f, 0.f);
				ImGui::Text(";");
			}
		}
	} else {
		for (ScriptUniqueDataCursor c(&ty); !c.done(); c.advance()) {
			ImGui::PushID((DataMember*)c);
			Type(uiact, &c->m_type);
			ImGui::SameLine();
			ImGui::Text("field_%x", c->m_offset);	
			Init(uiact, c);
			ImGui::SameLine(0.f, 0.f);
			ImGui::Text(";");
			ImGui::PopID();
		}
	}
	if (ty.blob->m_functions) {
		uint32_t numFunctions = ty.blob->m_functions.size();
		for (uint32_t i=0; i<numFunctions; i++) {
			Function *fn = &ty.blob->m_functions[i];
			Signature(uiact, i, fn->prototype, (void*)fn, &ty);
			ImGui::SameLine(0.f, 0.f);
			if (!fn->m_scriptFunc.m_ptr)
				ImGui::Text(";");
			else if (fn->m_scriptFunc.size() == 0) {
				ImGui::Text(" {");
				ImGui::SameLine();
				ImGui::TextDisabled("/* empty */");
				ImGui::SameLine();
				ImGui::Text("}");
			} else {
				ImGui::Text(" {");
				ImGui::Indent();
				for (auto& m : fn->m_locals) {
					Type(uiact, &m.m_type);
					ImGui::SameLine();
					ImGui::Text("local_%x", m.m_offset);
					Init(uiact, &m);
					ImGui::SameLine(0.f, 0.f);
					ImGui::Text(";");
				}
				ByteCode(uiact, fn->m_scriptFunc.begin(), fn->m_scriptFunc.end());
				ImGui::Unindent();
				ImGui::Text("}");
			}
		}
	} else {
		ImGui::TextDisabled("// no functions");
	}
	ImGui::Unindent();
	ImGui::Text("}");
#endif
}
