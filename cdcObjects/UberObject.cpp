#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <random>
#include <set>
#include <type_traits>
#include <utility>
#include <vector>
#include "cdcAnim/AnimComponentV2.h"
#include "cdcAnim/AnimFragment.h"
#include "cdcCollide/NavMesh.h"
#include "cdcKit/Animation/anitracker.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcScript/NativeValues.h"
#include "cdcScript/ScriptType.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/GameTracker.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/InstanceProcess.h"
#include "cdcWorld/InstncG2.h"
#include "cdc/dtp/objectbasedata.h"
#include "game/AI/EnemyUpdate.h"
#include "game/Actor/HealthSystem.h"
#include "game/Actor/MovementUpdate.h"
#include "game/DX3Player.h"
#include "game/ObjectParticles.h"
#include "game/Weapon/WeaponUpdate.h"
#include "game/dtp/camerashake.h"
#include "cdcSound/CinematicCues.h"
#include "cdcResource/ScriptSection.h"
#include "cdcResource/SectionRecord.h"
#include "cdcScript/ScriptType.h"
#include "game/SequencerUpdate.h"
#include "cdcLocale/localstr.h"
#include "cdcRender/CommonRenderModelInstance.h"
#include "cdcRender/surfaces/TextureMap.h"
#include "cdcSound/SoundGroups.h"
#include "cdcSound/SoundRooms.h"
#include "cdcResource/DTPTypes.h"
#include "cdcResource/ResolveSection.h"
#include "ObjectScreen.h"
#include "SectionPlace.h"
#include "UberObject.h"
#include "UberObjectUse.h"
#include "game/script/game/Anchor.h"

static std::vector<UberObjectComposite*> composites;

void UBEROBJECT_Process(Instance *instance, GameTracker *gameTracker) { // 0x710990
	if (auto *composite = UberObjectComposite::Get(instance))
		composite->Process(gameTracker->seconds);
}

void UBEROBJECT_RemoveSections(Instance *instance) {
	auto *composite = UberObjectComposite::Get(instance);
	const uint32_t count = composite ? static_cast<dtp::UberObjectProp*>(instance->object->data)->numSections : 0;
	for (uint32_t i=0; i<count; i++)
		if (Instance *section = composite->GetSection(i))
			INSTANCE_PlainDeath(section);
}

Instance *UBEROBJECT_BirthSectionInstance(Instance *parent, uint32_t modelIndex, uint32_t id) {
	// TODO
	Instance *instance = InstanceManager::CreateInstance2();
	instance->DefaultInit(
		parent->object,
		modelIndex,
		id,
		parent->intro,
		parent->introData,
		&parent->position,
		&parent->rotation,
		/*pDerivedObject=*/ nullptr,
		/*flags=*/ 0);

	instance->position = parent->position; // but DefaultInit just did that
	instance->rotation = parent->rotation; // but DefaultInit just did that

	// TODO

	instance->m_streamComponent__m_birthStreamUnitID = parent->m_streamComponent__m_birthStreamUnitID;

	// TODO

	instance->objectComponent.SetInstance(instance);

	// TODO

	dtp::ObjectBaseData *dtpData = instance->object->dtpData;
	if (dtpData->hasAnimGraph || dtpData->numHostedAnimGraphs) {
		dtp::Model *model = instance->GetModels()[modelIndex];
		instance->animComponentV2 = new cdc::AnimComponentV2(instance);
		instance->animComponentV2->Init(model);
	}

	return instance;
}

UberObjectComposite::UberObjectComposite(Instance *instance, bool deferSectionInit) {
	auto *prop = (dtp::UberObjectProp*) instance->object->data; // actually reads a cached version thereof
	UserDataComponent::CreateIfNeeded(instance)->userData = this;
	// TODO
	this->instance = instance;
	// TODO

	((cdc::InstanceDrawable*)instance->instanceDrawable)->EnableNoDraw();

	numSections = prop->numSections;
	sectionList = new int32_t[numSections];
	for (uint32_t i=0; i<numSections; i++)
		sectionList[i] = 0x7FFFFFFF;

	motions.resize(numSections);
	sounds.resize(numSections);
	obstacles.resize(numSections);
	highlightable.assign(numSections, true);
	for (uint32_t i=0; i<numSections; i++)
		motions[i].resize(prop->sectionList[i].numMotions);
	places.assign(numSections, SECTION_Place(instance->position, instance->rotation));

	state = std::make_shared<UberObjectState>(*prop, static_cast<UberObjectHost&>(*this));
	composites.push_back(this);

	if (!deferSectionInit)
		CreateSections(instance);
}

UberObjectComposite::~UberObjectComposite() {
	for (uint32_t i=0; i<numSections; i++)
		EndEffects(i);
	composites.erase(std::remove(composites.begin(), composites.end(), this), composites.end());
	delete[] sectionList;
	SCREEN_CloseAll(instance->introUniqueID);
}

UberObjectComposite *UberObjectComposite::Get(Instance *instance) {
	return instance && instance->userDataComponent ?
		dynamic_cast<UberObjectComposite*>(instance->userDataComponent->userData) : nullptr;
}

uint32_t CurrentBirthID = 0x1000000; // how is this initialized

void UberObjectComposite::CreateSections(Instance *instance) {
	if (!createdSections) {
		createdSections = true;
		auto *prop = (dtp::UberObjectProp*) instance->object->data; // actually reads a cached version thereof
		if (sectionsIntroUniqueID == ~0u) {
			sectionsIntroUniqueID = CurrentBirthID;
			CurrentBirthID += prop->numSections;
		}

		for (uint32_t i=0; i<numSections; i++) {
			Instance *child = CreateSectionInstance(instance, &prop->sectionList[i], i);
			sectionList[i] = child ? child->introUniqueID : 0x7FFFFFFF;
			if (!child)
				state->RemoveSection(i);
		}
		PlaceSections();
	}
}

// Whether states and transitions choose the animations of the section
static bool animatedByState(const dtp::UberObjectProp::SectionProp& section) {
	for (uint32_t i=0; i<section.numTransitions; i++)
		if (section.transitions[i].flags & 1)
			return true;
	for (uint32_t i=0; i<section.numStates; i++)
		for (uint32_t j=0; j<section.states[i].numEnterActions; j++)
			if (auto kind = section.states[i].enterActions[j].kind; kind >= 2 && kind <= 4)
				return true;
	return false;
}

Instance *UberObjectComposite::CreateSectionInstance(Instance *instance, dtp::UberObjectProp::SectionProp *info, uint32_t index) {
	Instance *child = UBEROBJECT_BirthSectionInstance(instance, info->modelIndex, sectionsIntroUniqueID + index);
	// TODO
	if (child) {
		// TODO
		new UberObjectSection(child, this, info, index); // owned by the child
		cdc::G2Instance_SetTransformsToIdentity(child);
		if (child->animComponentV2) {
			child->animComponentV2->SetSectionAnimation(info->animation, info->choosesLoop ? info->loop != 0 : -1); // 0x4F4AA7
			if (SECTION_IsAttached(*info, index, numSections))
				child->animComponentV2->heldSegment = SECTION_PointSegment(
					child->GetMeshComponent().GetBaseModel(), info->ownPointKind, info->ownPoint);
			// Without a graph it repeats the first animation. A door would keep opening, so hold its
			// first frame until something plays.
			if (!child->animComponentV2->HasGraph() && animatedByState(*info))
				child->animComponentV2->mTimeScale = 0.f;
		}
	}
	return child;
}

UberObjectSection::UberObjectSection(Instance *instance, UberObjectComposite *composite, dtp::UberObjectProp::SectionProp *info, uint32_t index) :
	state(composite->GetState()), index(index)
{
	UserDataComponent::CreateIfNeeded(instance)->userData = this;
	// TODO
}

UberObjectSection::~UberObjectSection() {
	if (auto s = state.lock())
		s->RemoveSection(index);
}

// Only whole sections can move so far
static bool isSupported(const dtp::UberObjectProp::Motion& motion) { return motion.bone == 0 && motion.axis < 3; }

bool UberObjectComposite::StartMotion(uint32_t section, uint32_t motion, uint32_t mode) {
	if (section >= motions.size() || motion >= motions[section].size())
		return true;
	motions[section][motion].Set(mode);
	return isSupported(static_cast<dtp::UberObjectProp*>(instance->object->data)->sectionList[section].motions[motion]);
}

void UberObjectComposite::RestoreMotions(std::vector<std::vector<SectionMotion>> const& saved) {
	if (saved.size() == motions.size())
		motions = saved;
}

// Reads the poses of the sections, so none of them may be moved before all places are known
cdc::Matrix UberObjectComposite::PlaceOf(uint32_t index, uint32_t depth) {
	auto& section = static_cast<dtp::UberObjectProp*>(instance->object->data)->sectionList[index];
	cdc::Matrix place;
	Instance *own = GetSection(index);
	Instance *host = depth < numSections && SECTION_IsAttached(section, index, numSections) ? GetSection(section.attachedTo) : nullptr;
	if (own && host) { // 0x707560
		const cdc::Matrix *pose = host->GetTransformComponent().m_matrix;
		cdc::Matrix point = SECTION_Point(host->GetMeshComponent().GetBaseModel(), section.hostPointKind, section.hostPoint, pose);
		if (pose)
			point = SECTION_Inverse(places[section.attachedTo]) * point;
		place = PlaceOf(section.attachedTo, depth + 1) * point *
			SECTION_Inverse(SECTION_Point(own->GetMeshComponent().GetBaseModel(), section.ownPointKind, section.ownPoint, nullptr));
	} else {
		place = SECTION_Place(instance->position, instance->rotation);
	}
	for (uint32_t i=0; i<motions[index].size(); i++)
		if (isSupported(section.motions[i]))
			SECTION_Shift(place, section.motions[i].axis, motions[index][i].Offset(MotionPath::Make(section, index, i,
				static_cast<dtp::IntroDataUberObject*>(instance->introData))));
	return place;
}

void UberObjectComposite::PlaceSections() {
	std::vector<cdc::Matrix> now(numSections);
	for (uint32_t i=0; i<numSections; i++)
		now[i] = PlaceOf(i, 0);
	for (uint32_t i=0; i<numSections; i++) {
		Instance *section = GetSection(i);
		if (!section || now[i] == places[i])
			continue;
		places[i] = now[i];
		cdc::G2Instance_Place(section, {now[i].m[3][0], now[i].m[3][1], now[i].m[3][2], instance->position.w}, SECTION_Angles(now[i]));
	}

	// The object isn't drawn, but its script has anchors there. The last section wins, as in retail
	dtp::Model *model = instance->GetNumModels() ? instance->GetMeshComponent().GetBaseModel() : nullptr;
	for (uint32_t i=0; i<numSections && model; i++) {
		Instance *section = motions[i].empty() ? nullptr : GetSection(i);
		dtp::Model *from = section && section->GetNumModels() ? section->GetMeshComponent().GetBaseModel() : nullptr;
		if (from)
			SECTION_Carry(section->GetTransformComponent().m_matrix, from->GetNumSegments(),
				instance->GetTransformComponent().m_matrix, model->GetNumSegments());
	}
}

void UberObjectComposite::MoveSections(float seconds) { // 0x70E7A0
	auto *prop = static_cast<dtp::UberObjectProp*>(instance->object->data);
	const auto keep = state;
	for (uint32_t i=0; i<numSections; i++)
		for (uint32_t j=0; j<motions[i].size(); j++)
			if (keep->HasSection(i) && motions[i][j].Update(MotionPath::Make(prop->sectionList[i], i, j,
				static_cast<dtp::IntroDataUberObject*>(instance->introData)), seconds))
				keep->SendTrigger(i, UberObjectState::MotionEnded);
	PlaceSections();
}

cdc::SoundComponent::Place UberObjectComposite::SoundPlace(uint32_t index) { // 0x5F0B30
	return [section = GetSection(index)](int16_t marker) -> cdc::Vector {
		const cdc::Vector3 at = Anchor::Of(section, marker).GetPosition();
		return {at.x, at.y, at.z, 1.f};
	};
}

void UberObjectComposite::UpdateSounds() {
	for (uint32_t i=0; i<numSections; i++)
		if (GetSection(i))
			sounds[i].Update(SoundPlace(i));
}

// Effects call scripts in the same way as cinematics. 0x773D20, 0x7C6A30
void UberObjectComposite::CallScript(const dtp::HitEffect& effect, const dtp::HitEffect::Part& part) {
#ifdef ICARUS_NATIVE_RESOURCES
	const auto& call = effect.calls[part.Words()[1]];
#else
	cdc::CinematicCue call;
	if (!cdc::CINEMATIC_ReadCall({}, part.NumWords() > 1 ? part.Words()[1] : 0, call)) {
		fprintf(stderr, "Uber object %x: malformed call of an effect\n", instance->introUniqueID);
		return;
	}
#endif
	const cdc::ScriptType *type = static_cast<cdc::ScriptSection*>(cdc::g_resolveSections[8])->FindScript(call.script);
	const std::string_view name = type && type->blob && type->blob->m_nativeScriptName ? type->blob->m_nativeScriptName : "an unknown script";
	if (name == "smartfunction_camerashake_start" || name == "smartfunction_camerashake_play") {
		const uint32_t id = DTPDataSection::getId(call.object); // this one is for a shake, not for an instance
		if (const auto *shake = id < 0x18000 ? cdc::getDtp<dtp::CameraShake>(id) : nullptr)
			return WEAPON_Shake(*shake);
	}
	fprintf(stderr, "Uber object %x: an effect calls %.*s, which is skipped\n", instance->introUniqueID, int(name.size()), name.data());
}

// One thing that an effect does at its time. 0x6057A0, 0x5808C0
void UberObjectComposite::StartPart(uint32_t index, const dtp::HitEffect& effect, const dtp::HitEffect::Part& part) {
	using Effect = dtp::HitEffect;
	const uint32_t id = uint32_t(sectionList[index]);
	const auto skipped = [&](uint32_t type) {
		static std::set<uint32_t> reported;
		if (reported.insert(type).second)
			fprintf(stderr, "Uber object %x: effects of type %u are not supported\n", instance->introUniqueID, type);
	};
	if (part.What() == Effect::Part::Sound) // those that are everywhere are heard at the object here
		return sounds[index].Play(effect.Sound(part), part.SoundMarker(), part.SoundFollows(), SoundPlace(index));
	if (part.What() != Effect::Part::Effect)
		return skipped(0x10000 | part.What());
	switch (part.Type()) {
	case 0: case 0x12: case 0x13: case 0x1F: case 0x2A: // nothing in retail either
	case Effect::EndTrails: case Effect::EndTrailsToo:
		return;
	case Effect::Particles:
		return OBJECTPARTICLES_Start(id, DTPDataSection::getId(effect.file), uint16_t(part.Half(1)), part.Half(2));
	case Effect::EndEmitters: case Effect::EndEmittersToo:
		if (part.Half(2)) // of who uses or holds it
			return skipped(part.Type() | uint32_t(part.Half(2)) << 16);
		return OBJECTPARTICLES_EndEmitters(id, part.Half(1));
	case Effect::RemoveParticles:
		return OBJECTPARTICLES_RemoveGroup(uint8_t(part.Half(1)));
	case Effect::Light:
		return OBJECTPARTICLES_StartLight(id, DTPDataSection::getId(part.NumWords() > 1 ? part.Words()[1] : 0), effect.Real(part, 2));
	case Effect::CallScript:
		return CallScript(effect, part);
	}
	skipped(part.Type());
}

void UberObjectComposite::UpdateEffects(float seconds) { // 0x58CFF0
	effects.erase(std::remove_if(effects.begin(), effects.end(), [&](RunningEffect& running) {
		const auto *effect = GetSection(running.section) ? cdc::getDtp<dtp::HitEffect>(running.id) : nullptr;
		if (!effect)
			return true;
		const float from = std::exchange(running.frame, running.frame + seconds * 30.f);
		return !effect->Play(from, running.frame, [&](const dtp::HitEffect::Part& part) { StartPart(running.section, *effect, part); });
	}), effects.end());
}

// Box around the model of a section, in its own axes
static bool boxOf(Instance *section, cdc::Vector& min, cdc::Vector& max, cdc::Matrix& place) {
	auto *drawable = static_cast<cdc::InstanceDrawable*>(section->instanceDrawable);
	auto& transform = section->GetTransformComponent();
	if (!drawable || !transform.m_matrix || !drawable->GetBoundingBox(&min, &max))
		return false;
	place = transform.m_matrix[transform.GetNotAnimated() ? 0 : -1];
	return true;
}

// 0x709C40. It stays where the section is now. TODO: retail takes the box around its collision
void UberObjectComposite::PlaceObstacles() {
	for (uint32_t i=0; i<numSections; i++) {
		auto& wanted = obstacles[i];
		Instance *section = std::exchange(wanted.isWanted, false) ? GetSection(i) : nullptr;
		cdc::Vector min, max;
		cdc::Matrix place;
		cdc::NavObstacle obstacle;
		if (section && boxOf(section, min, max, place) && cdc::NavObstacle::Make(min, max, wanted.scale, wanted.offset, place, obstacle)) {
			MOVEMENT_SetObstacle(uint32_t(sectionList[i]), obstacle);
			wanted.exists = true;
		}
	}
}

void UberObjectComposite::MakeNoise(uint32_t index, const dtp::UberObjectProp::Action& action) { // 0x70CE40
	enum Mode : uint32_t { Once = 0, Lasting = 1, LastingAtOrigin = 2 };
	float values[10];
	static_assert(sizeof(values) <= sizeof(action.args));
	std::memcpy(values, action.args, sizeof(values));
	Instance *section = GetSection(index);
	cdc::Vector min, max, at {section->position.x, section->position.y, section->position.z, 0.f};
	cdc::Matrix place;
	const uint32_t mode = action.args[9];
	const bool atMiddle = mode != LastingAtOrigin || (action.args[10] >> 8 & 0xFF);
	if (boxOf(section, min, max, place))
		for (int i=0; i<3; i++) {
			at.vec128[i] = place.m[3][i];
			for (int j=0; j<3; j++)
				at.vec128[i] += place.m[j][i] * (values[6 + j] + (atMiddle ? (min.vec128[j] + max.vec128[j]) / 2.f : 0.f));
		}
	// TODO: args 1 (whether it goes through walls?), 2 (seconds that it is remembered) and 4 (how alarming it is)
	const Disturbance what {at, values[0], action.args[3] == 1, action.args[5], uint32_t(section->introUniqueID)};
	if (mode == Once)
		ENEMY_Disturb(what);
	else if (mode == Lasting || mode == LastingAtOrigin)
		ENEMY_KeepDisturbing(what);
}

void UberObjectComposite::EndEffects(uint32_t section) {
	if (std::exchange(obstacles[section].exists, false))
		MOVEMENT_RemoveObstacle(uint32_t(sectionList[section]));
	obstacles[section].isWanted = false;
	ENEMY_EndDisturbing(uint32_t(sectionList[section]));
}

void UberObjectComposite::TriggerLinked(uint32_t object, uint32_t trigger) { // 0x704F40
	if (auto *other = Get(Instance::Find(object))) {
		const auto target = other->state; // scripts can delete the object
		for (uint32_t i=0, count=other->numSections; i<count; i++)
			target->SendTrigger(i, trigger);
	}
}

void UberObjectComposite::Process(float seconds) {
	if (auto *extra = static_cast<dtp::IntroDataUberObject*>(instance->introData))
		state->SendStartEvents(extra->startEvents, extra->numStartEvents);
	state->Process(seconds);
	MoveSections(seconds);
	UpdateEffects(seconds);
	UpdateSounds();
	PlaceObstacles();
	lastTarget = nullptr;
	repeatedOutputs = 0;
	// TODO
}

void UberObjectComposite::RestoreHighlightable(std::vector<uint8_t> const& saved) {
	if (saved.size() == highlightable.size())
		highlightable = saved;
}

// Retail asks the script when a state begins (0x7072A0), here it is asked while the section would shine.
// TODO: there, things that the player can take shine as well (0x660190)
void UberObjectComposite::UpdateHighlights(const dtp::HighlightSettings *settings, cdc::VectorArg position, cdc::VectorArg direction) { // 0x723430
	for (uint32_t i=0; i<numSections; i++) {
		Instance *section = GetSection(i);
		auto *drawable = section ? static_cast<cdc::InstanceDrawable*>(section->instanceDrawable) : nullptr;
		if (!drawable)
			continue;
		drawable->highlight = 0.f;
		auto& prop = static_cast<dtp::UberObjectProp*>(instance->object->data)->sectionList[i];
		const auto& base = *instance->object->dtpData;
		cdc::Vector min, max;
		cdc::Matrix place;
		if (!settings || !highlightable[i] || !(prop.hasOwnHighlight ? prop.isHighlighted : base.isHighlighted) ||
			drawable->QueryNoDraw() || state->FindUse(i) < 0 || !boxOf(section, min, max, place))
			continue;
		cdc::Vector middle {place.m[3][0], place.m[3][1], place.m[3][2], 1.f};
		for (int a=0; a<3; a++)
			for (int b=0; b<3; b++)
				middle.vec128[b] += place.m[a][b] * (min.vec128[a] + max.vec128[a]) / 2.f;
		const float strength = HIGHLIGHT_Strength(*settings, position, direction, middle, base.highlightFromAnyAngle);
		if (strength > settings->minimum && ScriptAllowsUse())
			drawable->highlight = strength;
	}
}

void UBEROBJECT_UpdateHighlights(const dtp::HighlightSettings *settings, cdc::VectorArg position, cdc::VectorArg direction) {
	for (size_t i=0; i<composites.size(); i++)
		composites[i]->UpdateHighlights(settings, position, direction);
}

bool UBEROBJECT_FindTarget(cdc::VectorArg position, cdc::VectorArg direction, UberObjectTarget& target) {
	target.distance = FLT_MAX;
	bool found = false;
	for (size_t i=0; i<composites.size(); i++)
		found |= composites[i]->FindTarget(position, direction, target);
	return found;
}

uint32_t UBEROBJECT_ActionName(const UberObjectTarget& target) { // DTP 86885, by the input at +0x10 of its entries
	switch (target.input) {
	case 10: return 13740; // search
	case 13: case 14: return 13748; // break through
	default: return 13744; // use
	}
}

void UBEROBJECT_Use(const UberObjectTarget& target) {
	if (auto *composite = UberObjectComposite::Get(Instance::Find(target.object)))
		composite->Use(target.section, target.transition);
}

static bool needsMissingScreen(const dtp::UberObjectProp::SectionProp& section) {
	std::vector<const char*> paths;
	for (uint32_t i = 0; i < section.numScreens; i++) {
		auto& screen = section.screens[i];
		auto *description = screen.kind == 1 && screen.description ? cdc::getDtp<dtp::ScaleformScreen>(*screen.description) : nullptr;
		paths.push_back(description ? description->path : nullptr);
	}
	return section.numScreens && !SCREEN_AreEnough(paths);
}

// The e-mails of a computer
static std::vector<ScreenMail> collectMails(const dtp::IntroDataUberObject& extra, uint32_t computer) {
	std::vector<ScreenMail> mails;
	for (uint32_t i = 0; i < extra.numEMail; i++) {
		auto *mail = cdc::getDtp<dtp::EMail>(extra.email[i]);
		if (!mail) {
			fprintf(stderr, "Computer %x: e-mail %x is missing\n", computer, extra.email[i]);
			continue;
		}
		const uint32_t record = mail->picture ? DTPDataSection::getId(mail->picture) : ~0u;
		auto *picture = record != ~0u ? cdc::getDtp<dtp::EMailPicture>(record) : nullptr;
		const uint32_t reaction = mail->hasReaction && mail->reaction ? DTPDataSection::getId(mail->reaction) : 0;
		mails.push_back({extra.email[i], mail->stridx_from, mail->stridx_to, mail->stridx_subject, mail->stridx_body,
			mail->type, picture ? picture->texture : 0, SCREEN_WasRead(extra.email[i]), mail->hasReaction != 0, reaction});
	}
	static bool reported = false;
	if (extra.numConditionalEMail && !std::exchange(reported, true)) // TODO: 0x7E4EFE
		fprintf(stderr, "Computer %x: e-mails with a condition are not implemented and left out, also on other computers\n", computer);
	return mails;
}

// Retail also asks whether others are in the way (Transition::flags & 0x20) and whether the player
// is busy, which can't be known here.
bool UberObjectComposite::FindTarget(cdc::VectorArg position, cdc::VectorArg direction, UberObjectTarget& target) { // 0x7095A0
	constexpr float unitsPerMeter = 316.05f; // 0xA9EBF0
	bool found = false;
	for (uint32_t i=0; i<numSections; i++) {
		const int32_t transition = state->FindUse(i);
		auto *use = state->GetUse(i);
		Instance *section = transition >= 0 && use ? GetSection(i) : nullptr;
		if (!section || !section->GetTransformComponent().m_matrix)
			continue;
		// TODO: retail shows no prompt while the player does one of use->playerActions (0x7AF3D0)
		if (use->numPlayerActions && needsMissingScreen(static_cast<dtp::UberObjectProp*>(instance->object->data)->sectionList[i]))
			continue;
		auto *drawable = static_cast<cdc::InstanceDrawable*>(section->instanceDrawable);
		if (!drawable || drawable->QueryNoDraw())
			continue;
		auto& transform = section->GetTransformComponent();
		const cdc::Matrix& matrix = transform.m_matrix[transform.GetNotAnimated() ? 0 : -1];
		cdc::Vector min, max;
		float distance;
		if (!drawable->GetBoundingBox(&min, &max) || !cdc::RayHitsBox(position, direction, matrix, min, max, distance) ||
			distance >= target.distance || distance > use->range * unitsPerMeter ||
			use->needsFacing && !cdc::FacesSide(direction, matrix, use->axis) ||
			IsHidden(position, direction, distance) || !ScriptAllowsUse())
			continue;
		auto& t = static_cast<dtp::UberObjectProp*>(instance->object->data)->sectionList[i].transitions[transition];
		// TODO: objects of type 0x41B can name each section, 0x704940. The first level has none
		target = {uint32_t(instance->introUniqueID), i, transition, t.input, distance, instance->intro ? instance->intro->stridx_name : uint16_t(0), min, max, matrix};
		found = true;
	}
	return found;
}

// Whether something other than this object is in front of what is at that distance
bool UberObjectComposite::IsHidden(cdc::VectorArg position, cdc::VectorArg direction, float distance) {
	constexpr float depth = 0.1f * 316.05f; // things can be sunk into a wall. Not from retail
	if (distance <= depth)
		return false;
	std::vector<uint32_t> own(sectionList, sectionList + numSections);
	own.push_back(uint32_t(instance->introUniqueID));
	const CollisionQuery query {CollisionQuery::SIGHT, own.data(), uint32_t(own.size())};
	CollisionHit hit;
	return COLLISION_Line(position, position + direction * (distance - depth), query, hit);
}

bool UberObjectComposite::ScriptAllowsUse() { // 0x841300
	cdc::GCPtr<NsInstance> script = instance->m_scriptObject;
	cdc::Function *function = script ? cdc::FindUberObjectCanUse(script->GetType()) : nullptr;
	if (!function)
		return true;
	uint32_t allowed = 0; // stays if the script fails
	script->CallFunction(script->GetFunction(script->GetState(), function->prototype->vtIndex), 0, nullptr, &allowed);
	return uint8_t(allowed) != 0;
}

void UberObjectComposite::Use(uint32_t section, int32_t transition) { // 0x708450
	const auto keep = state;
	cdc::GCPtr<NsInstance> script = instance->m_scriptObject;
	if (cdc::Function *function = script ? cdc::FindUberObjectUsed(script->GetType()) : nullptr)
		script->CallFunction(script->GetFunction(script->GetState(), function->prototype->vtIndex), 0, nullptr, nullptr);
	DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
	keep->Use(section, transition, player && player->instance ? uint32_t(player->instance->introUniqueID) : ~0u);
}

Instance *UberObjectComposite::GetSection(uint32_t index) {
	return index < numSections ? Instance::Find(sectionList[index]) : nullptr;
}

bool UberObjectComposite::HasScript() {
	NsInstance *script = instance->m_scriptObject.Get();
	return script && cdc::FindUberObjectReaction(script->GetType());
}

void UberObjectComposite::React(uint32_t reaction, uint32_t objectId, uint32_t user) {
	cdc::GCPtr<NsInstance> script = instance->m_scriptObject;
	cdc::Function *function = cdc::FindUberObjectReaction(script->GetType());
	cdc::UberObjectEventValue event(objectId ? objectId : instance->object->dword14, user, reaction, script->GetType());
	cdc::DataValue argument {};
	argument.nativeValue = &event;
	script->CallFunction(script->GetFunction(script->GetState(), function->prototype->vtIndex), 1, &argument, nullptr);
	SEQUENCER_Reaction(uint32_t(instance->introUniqueID), reaction); // 0x704DF0, always as this object
}

void UberObjectComposite::SendOutput(uint32_t output) { // 0x711AC0, of the DX3 object
	auto *extra = static_cast<dtp::IntroDataUberObject*>(instance->introData);
	if (!extra || !extra->HasLinks())
		return;
	for (uint32_t i=0; i<extra->numLinks; i++) {
		auto& link = extra->links[i];
		if (link.output != output)
			continue;
		Instance *other = Instance::Find(link.target);
		if (!other) {
			// TODO: retail sends it when the unit of the target is loaded
			fprintf(stderr, "Uber object %x: output %u is lost, %x is not loaded\n", instance->introUniqueID, output, link.target);
			continue;
		}
		UberObjectComposite *target = Get(other);
		if (!target)
			continue;
		if (target == lastTarget && repeatedOutputs++ >= 10) // objects can be linked in a circle
			continue;
		lastTarget = target;
		target->state->Event(link.event);
	}
}

void UberObjectComposite::Broadcast(uint32_t signal) { // 0x4F4070
	for (size_t i=0; i<composites.size(); i++)
		composites[i]->state->Signal(signal);
}

uint32_t UberObjectComposite::Setting(uint32_t id) const { // 0x4EF330
	if (const auto *extra = static_cast<const dtp::IntroDataUberObject*>(instance->introData); extra && extra->HasLinks())
		for (uint32_t i = 0; i < extra->numSettings; i++)
			if (extra->settings[i].id == id)
				return extra->settings[i].value ? *extra->settings[i].value : 0;
	const auto& prop = state->GetProp();
	return id < prop.numSettings && prop.settings[id].value ? *prop.settings[id].value : 0;
}

bool UberObjectComposite::ChangeLook(Instance *section, const dtp::UberObjectProp::LookChange& change) { // 0x708F60
	auto& models = static_cast<cdc::InstanceDrawable*>(section->instanceDrawable)->m_renderModelInstances;
	if (change.hasMaterial) {
		if (auto *material = static_cast<cdc::IMaterial*>(cdc::g_resolveSections[10]->GetBasePointer(change.material))) {
			for (auto *model : models)
				if (model)
					model->SetMaterial(change.materialGroup, material);
		} else
			fprintf(stderr, "Uber object %x: material %x is not loaded\n", instance->introUniqueID, change.material);
	}
	if (change.hasParameter) {
		if (change.parameter >= std::extent_v<decltype(cdc::RenderModelInstanceData::instanceParams)>)
			return false;
		for (auto *model : models)
			if (model)
				static_cast<cdc::CommonRenderModelInstance*>(model)->accessInstanceData()->instanceParams[change.parameter] =
					{change.Parameter(0), change.Parameter(1), change.Parameter(2), change.Parameter(3)};
	}
	if (change.hasTexture && change.texture) {
		auto *texture = static_cast<cdc::RenderResource*>(cdc::g_resolveSections[5]->GetBasePointer(change.texture));
		if (auto *map = dynamic_cast<cdc::TextureMap*>(texture)) {
			if (change.textureSlot >= 4)
				return false;
			for (auto *model : models)
				if (model)
					model->SetInstanceTexture(change.textureGroup, change.textureSlot, map);
		} else
			fprintf(stderr, "Uber object %x: texture %x is not loaded\n", instance->introUniqueID, change.texture);
	}
	return true;
}

bool UberObjectComposite::Act(uint32_t index, const dtp::UberObjectProp::Action& action) { // 0x4F51D0
	Instance *section = GetSection(index);
	if (!section)
		return true;
	switch (action.kind) {
	case 0:
		return true;
	case 1:
		return section->GetMeshComponent().SetRenderModel(uint8_t(action.args[0]));
	case 2:
	case 3: // again and again. 4 is another way to play one
		PlayAnimation(index, action.args[0] >> 16, action.kind == 3);
		return true;
	case 5:
		EndEffects(index);
		static_cast<cdc::InstanceDrawable*>(section->instanceDrawable)->EnableNoDraw();
		INSTANCE_PlainDeath(section);
		return true;
	case 9: { // hides parts, for example the glass of a door that broke
#ifdef ICARUS_NATIVE_RESOURCES
		section->GetMeshComponent().hiddenGroups = action.args[0]; // the converter put the value here
#else
		if (const auto *hidden = reinterpret_cast<const uint32_t*>(action.args[0]))
			section->GetMeshComponent().hiddenGroups = *hidden;
#endif
		return true;
	}
	case 0x19: { // for example the water of a tap. 0x58D290
		const auto *effect = action.args[0] ? cdc::getDtp<dtp::HitEffect>(action.args[0]) : nullptr;
		if (effect && effect->file)
			effects.push_back({index, action.args[0], 0.f});
		else if (action.args[0])
			fprintf(stderr, "Uber object %x: effect %x is not loaded\n", instance->introUniqueID, action.args[0]);
		return true;
	}
	case 0x1C: // the marker is the upper half of the second one
		sounds[index].Play(static_cast<dtp::SoundPlex*>(DTPDataSection::getPointer(action.args[0])),
			int16_t(action.args[1] >> 16), action.args[1] & 1, SoundPlace(index));
		return true;
	case 0x1D: // one of the list of the object
		sounds[index].Start(section->object->dtpData->sounds, section->object->dtpData->numSounds, uint8_t(action.args[0]), SoundPlace(index));
		return true;
	case 0x1E:
		sounds[index].End(uint8_t(action.args[0]), action.args[0] >> 16);
		return true;
	case 0x1F: // of a sound group
	case 0x20: {
		float to, seconds;
		std::memcpy(&to, &action.args[1], 4);
		std::memcpy(&seconds, &action.args[2], 4);
		cdc::gSoundGroups.Fade(action.args[0], action.kind == 0x1F ? cdc::SoundGroups::kVolume : cdc::SoundGroups::kPitch, to, seconds);
		return true;
	}
	case 0x23: // people have to go around it, for example a locked door
		if (auto& wanted = obstacles[index]; !wanted.exists) {
			std::memcpy(wanted.scale, action.args, sizeof(wanted.scale));
			for (float& scale : wanted.scale)
				scale /= 100.f;
			std::memcpy(wanted.offset, action.args + 3, sizeof(wanted.offset));
			wanted.isWanted = true;
		}
		return true;
	case 0x24: // 0x708B80
		if (std::exchange(obstacles[index].exists, false))
			MOVEMENT_RemoveObstacle(uint32_t(sectionList[index]));
		obstacles[index].isWanted = false;
		return true;
	case 0x25:
		return OpenScreen(index, int32_t(action.args[0]));
	case 0x26: // 0x711F6D, a movie over the picture. The game can also keep one from the last time
		return OpenScreen(index, int32_t(action.args[0]));
	case 0x27: // 0x71200B
		SCREEN_Close(instance->introUniqueID, index);
		return true;
	case 0x2D:
		MakeNoise(index, action);
		return true;
	case 0x2E: // 0x704700
		ENEMY_EndDisturbing(uint32_t(section->introUniqueID));
		return true;
	case 0x5A: // opens or closes portals, through which retail draws the next room. Here all rooms are drawn
		return true;
	case 0x36: { // lets sound through a door, over the time of an animation. 0x70C4C0
		const auto *extra = static_cast<const dtp::IntroDataUberObject*>(instance->introData);
		if (!extra || !extra->HasLinks() || extra->soundRoom == -1)
			return true;
#ifdef ICARUS_NATIVE_RESOURCES
		uint32_t value = action.args[1]; // the converter put it here
#else
		uint32_t value = action.args[1] ? *reinterpret_cast<const uint32_t*>(action.args[1]) : 0;
#endif
		if (action.args[0] == 1)
			value = Setting(value);
		float openness = 0.f, seconds;
		if (action.args[0] <= 1)
			std::memcpy(&openness, &value, 4);
		const int16_t animation = int16_t(action.args[3]);
		if (animation == -1)
			std::memcpy(&seconds, &action.args[2], 4);
		else
			seconds = AnimationLength(index, uint16_t(animation));
		cdc::gSoundRooms.SetOpenness(instance->m_streamComponent__m_birthStreamUnitID, extra->soundRoom, openness, seconds);
		return true;
	}
	case 0x3F: // 0x711D30. It does not shine while somebody uses it, or it moves
		highlightable[index] = uint8_t(action.args[0]);
		return true;
	case 0x3A:
		return StartMotion(index, action.args[0], action.args[1]);
	case 0x4D: // 0x704FB0
	case 0x50: // 0x705050
	case 0x51: {
		auto *extra = static_cast<dtp::IntroDataUberObject*>(instance->introData);
		const auto kind = action.kind == 0x4D ? dtp::IntroDataUberObject::IsElevatorButton : dtp::IntroDataUberObject::IsElevator;
		if (!extra || !extra->HasLinks() || extra->linkedElevator != kind || !extra->elevatorIds)
			return true;
		if (action.kind == 0x4D)
			TriggerLinked(extra->elevatorIds[1], uint8_t(extra->elevatorIds[0]) ? UberObjectState::CallDown : UberObjectState::CallUp);
		else
			TriggerLinked(extra->elevatorIds[uint8_t(action.args[0]) ? 0 : 1],
				action.kind == 0x50 ? UberObjectState::OpenDoor : UberObjectState::CloseDoor);
		return true;
	}
	case 0x3D: { // for example a monitor that is switched on
		dtp::UberObjectProp::LookChange change;
		static_assert(sizeof(change) == sizeof(action.args));
		std::memcpy(&change, action.args, sizeof(change));
		return ChangeLook(section, change);
	}
	case 0x43: { // 0x70A540, all changes of a look of the section. -1 for none
		const auto& prop = static_cast<dtp::UberObjectProp*>(instance->object->data)->sectionList[index];
		bool done = true;
		if (action.args[0] < prop.numLooks)
			for (uint32_t i=0; i<prop.looks[action.args[0]].numChanges; i++)
				done &= ChangeLook(section, prop.looks[action.args[0]].changes[i]);
		return done;
	}
	case 0x52: { // 0x708C90. It makes the body of the section anew, here collision always follows the model
		const uint32_t flags = static_cast<dtp::UberObjectProp*>(instance->object->data)->sectionList[index].bodyFlags;
		if (flags & 1)
			return false; // TODO: physics would move it from now on
		if (flags & 2) {
			if (std::exchange(obstacles[index].exists, false))
				MOVEMENT_RemoveObstacle(uint32_t(sectionList[index]));
			obstacles[index] = {{1.f, 1.f, 1.f}, {0.f, 0.f, 0.f}, true, false};
		}
		return true;
	}
	case 0x21:
		if (uint8_t(action.args[0]))
			static_cast<cdc::InstanceDrawable*>(section->instanceDrawable)->DisableNoDraw();
		else
			static_cast<cdc::InstanceDrawable*>(section->instanceDrawable)->EnableNoDraw();
		return true;
	}
	return false;
}

bool UberObjectComposite::OpenScreen(uint32_t index, int32_t screen) { // 0x708BD0
	if (screen == -1) {
		SCREEN_Close(instance->introUniqueID, index);
		return true;
	}
	auto& section = static_cast<dtp::UberObjectProp*>(instance->object->data)->sectionList[index];
	if (screen < 0 || uint32_t(screen) >= section.numScreens)
		return false;
	auto& entry = section.screens[screen];
	auto *description = entry.kind == 1 && entry.description ? cdc::getDtp<dtp::ScaleformScreen>(*entry.description) : nullptr;
	const char *file = cdc::objectName(instance->object->dword14);
	const auto kind = description ? SCREEN_GetKind(description->path) : ObjectScreen::None;
	if (kind == ObjectScreen::None || !file)
		return false;
	std::string code;
	auto *extra = static_cast<dtp::IntroDataUberObject*>(instance->introData);
	if (auto *keycode = extra && extra->keycode ? cdc::getDtp<dtp::Keycode>(extra->keycode) : nullptr)
		if (const char *text = keycode->localized ? localstr_get(keycode->stridx_code) : keycode->code)
			code = text;
	ObjectScreen opened {uint32_t(instance->introUniqueID), index, description->movie, file, code, kind};
	if (kind == ObjectScreen::Newspaper) {
		auto *paper = extra ? extra->newspaper : nullptr;
		if (!paper || !SCREEN_ChooseNews(*paper, opened.news))
			fprintf(stderr, "Newspaper %x: it has no articles\n", instance->introUniqueID);
	}
	if (kind == ObjectScreen::EBook) {
		if (auto *book = extra && extra->ireader ? cdc::getDtp<dtp::IReader>(extra->ireader) : nullptr)
			opened.book = {book->stridx_title, book->stridx_text};
		else
			fprintf(stderr, "E-book %x: reader record %x is missing\n", instance->introUniqueID, extra ? extra->ireader : 0);
	}
	if (opened.IsComputer() && extra) {
		if (auto *keycode = extra->keycode ? cdc::getDtp<dtp::Keycode>(extra->keycode) : nullptr)
			opened.username = keycode->localized ? keycode->stridx_username : 0;
		opened.canBeHacked = extra->canBeHacked != 0;
		if (kind == ObjectScreen::Mailbox)
			opened.mails = collectMails(*extra, instance->introUniqueID);
	}
	SCREEN_Open(std::move(opened));
	return true;
}

const dtp::UberObjectProp::SectionProp *UBEROBJECT_GetSectionProp(uint32_t object, uint32_t section, uint32_t& instance) {
	auto *composite = UberObjectComposite::Get(Instance::Find(object));
	Instance *part = composite ? composite->GetSection(section) : nullptr;
	if (!part)
		return nullptr;
	instance = uint32_t(part->introUniqueID);
	return &static_cast<dtp::UberObjectProp*>(Instance::Find(object)->object->data)->sectionList[section];
}

void UBEROBJECT_LeaveScreen(uint32_t object, uint32_t section, uint32_t trigger) {
	SCREEN_Close(object, section);
	if (auto *composite = UberObjectComposite::Get(Instance::Find(object))) {
		const auto state = composite->GetState(); // scripts can delete the object
		state->SendTrigger(section, trigger);
	}
}

static cdc::AnimFragment *findAnimation(cdc::Object *object, uint32_t animation) {
	if (animation >= object->numAnims || !object->animations[animation].animID)
		return nullptr;
	const int handle = cdc::ANITRACKER_FindAnimation(object->animations[animation].animID);
	return handle != -1 ? cdc::aniTracker[handle].animationData : nullptr;
}

void UberObjectComposite::PlayAnimation(uint32_t section, uint32_t animation) { PlayAnimation(section, animation, false); }

void UberObjectComposite::PlayAnimation(uint32_t index, uint32_t animation, bool loop) { // 0x4EF060
	Instance *section = GetSection(index);
	if (section && animation != 0xFFFF && section->animComponentV2 && findAnimation(instance->object, animation)) {
		auto *prop = (dtp::UberObjectProp*) instance->object->data;
		section->animComponentV2->SetSectionAnimation(animation, loop); // the graph asks for it
		section->animComponentV2->TriggerStateTransition(prop->sectionList[index].animationTrigger);
		section->animComponentV2->mTimeScale = 1.f;
	}
}

float UberObjectComposite::AnimationLength(uint32_t section, uint32_t animation) {
	if (auto *fragment = findAnimation(instance->object, animation))
		return fragment->mKeyCount * fragment->mTimePerKey / 3000.f;
	fprintf(stderr, "Uber object %x: animation %u of section %u is not loaded, its transition ends at once\n",
		instance->introUniqueID, animation, section);
	return 0.f;
}

int32_t UberObjectComposite::RandomPercent() {
	static std::minstd_rand random;
	return int32_t(random() % 100);
}

uint32_t UberObjectComposite::HiddenGroups(uint32_t index) {
	Instance *section = GetSection(index);
	return section ? section->GetMeshComponent().hiddenGroups : 0;
}

void UberObjectComposite::SetHiddenGroups(uint32_t index, uint32_t groups) {
	if (Instance *section = GetSection(index))
		section->GetMeshComponent().hiddenGroups = groups;
}

bool UberObjectComposite::IsProtected() {
	auto *extra = static_cast<const dtp::IntroDataUberObject*>(instance->introData);
	return extra && extra->HasLinks() && extra->cannotBeDamaged;
}

bool UberObjectComposite::Hurt(uint32_t sectionId, float amount, uint32_t type, bool byPlayer) {
	const auto found = std::find(sectionList, sectionList + numSections, int32_t(sectionId));
	if (found == sectionList + numSections)
		return false;
	const auto keep = state; // scripts can delete the object
	const float factor = HealthData::Resistance(instance->object->dtpData->resistances, type);
	keep->Hurt(uint32_t(found - sectionList), {amount * factor, type, 0, byPlayer});
	return true;
}

void UBEROBJECT_Hurt(uint32_t section, float amount, uint32_t type, bool byPlayer) {
	for (size_t i=0; i<composites.size(); i++)
		if (composites[i]->Hurt(section, amount, type, byPlayer))
			return;
}

void UberObjectComposite::Report(Missing what, uint32_t kind) {
	static std::set<std::pair<Missing, uint32_t>> known;
	const char *names[] = {"trigger", "command", "action", "effect of breaking"};
	if (known.insert({what, kind}).second)
		fprintf(stderr, "Uber object %x: %s %x is not implemented and skipped, also in other objects\n",
			instance->introUniqueID, names[int(what)], kind);
}
