#pragma once
#include <cstdint>
#include <memory>
#include <vector>
#include "cdcMath/Math.h"
#include "cdcObjects/Highlight.h"
#include "cdcObjects/Objects.h"
#include "cdcObjects/SectionMotion.h"
#include "cdcObjects/UberObjectState.h"
#include "cdcSound/SoundComponent.h"
#include "cdc/dtp/objecttypes/uberobject.h"
#include "game/dtp/hiteffect.h"

// There is a string .\game\Objects\UberObject.cpp in DXHRDC.exe suggesting this file should go there,
// but Tomb Raider later moved it to cdcObjects/ which makes more sense IMO.

class Instance;
struct GameTracker;

Instance *UBEROBJECT_BirthSectionInstance(Instance *parent, uint32_t modelIndex, uint32_t id);

// The process function of the family. Sections have none, their composite takes care of them.
void UBEROBJECT_Process(Instance*, GameTracker*);

void UBEROBJECT_RemoveSections(Instance*); // at the end of the frame, if it has any

// Something that the player can use now
struct UberObjectTarget {
	uint32_t object; // id of the composite's instance
	uint32_t section;
	int32_t transition;
	uint8_t input; // see dtp::UberObjectProp::Transition
	float distance;
	uint16_t name; // in the localized strings, zero for none
	cdc::Vector min, max; // around the section, relative to the matrix
	cdc::Matrix matrix;
};

// The section that the player looks at, if it can be used. The direction has a length of one.
// Retail casts a ray at the collision of everything. This one tests boxes around the models of usable
// sections, which stay where a door was when closed, and then whether something is in front of them.
void UBEROBJECT_UpdateHighlights(const dtp::HighlightSettings *settings, cdc::VectorArg position, cdc::VectorArg direction); // none shines without settings
uint32_t UBEROBJECT_ActionName(const UberObjectTarget& target); // in the localized strings
bool UBEROBJECT_FindTarget(cdc::VectorArg position, cdc::VectorArg direction, UberObjectTarget& target);
void UBEROBJECT_Use(const UberObjectTarget& target);

// A shot or something else that hits the instance of a section. Ignored if it is something else
void UBEROBJECT_Hurt(uint32_t section, float amount, uint32_t type, bool byPlayer);

// From the screen of a section, which is closed. Triggers are those of UberObjectState::ScreenTrigger
void UBEROBJECT_LeaveScreen(uint32_t object, uint32_t section, uint32_t trigger);
// Null if it isn't there, else also the id of the section's instance
const dtp::UberObjectProp::SectionProp *UBEROBJECT_GetSectionProp(uint32_t object, uint32_t section, uint32_t& instance);

class UberObjectComposite : public ObjState, private UberObjectHost {
	Instance *instance; // 54
	bool createdSections = false; // 5D
	uint32_t sectionsIntroUniqueID = ~0u; // 60
	int32_t *sectionList = nullptr; // 64
	uint32_t numSections = 0; // 68
	UberObjectComposite *lastTarget = nullptr; // 84, only for comparison
	uint32_t repeatedOutputs = 0; // 88
	std::shared_ptr<UberObjectState> state; // the only strong reference
	std::vector<std::vector<SectionMotion>> motions; // of each section
	std::vector<cdc::Matrix> places; // of the sections, as they were put there
	std::vector<cdc::SoundComponent> sounds; // of each section. TODO: checkpoints don't keep them

	bool HasScript() override;
	void React(uint32_t reaction, uint32_t objectId, uint32_t user) override;
	void SendOutput(uint32_t output) override;
	void Broadcast(uint32_t signal) override;
	bool Act(uint32_t section, const dtp::UberObjectProp::Action& action) override;
	void PlayAnimation(uint32_t section, uint32_t animation) override;
	void PlayAnimation(uint32_t section, uint32_t animation, bool loop);
	bool ScriptAllowsUse();
	bool OpenScreen(uint32_t section, int32_t screen);
	bool StartMotion(uint32_t section, uint32_t motion, uint32_t mode);
	void MoveSections(float seconds);
	cdc::Matrix PlaceOf(uint32_t section, uint32_t depth);
	void PlaceSections();
	cdc::SoundComponent::Place SoundPlace(uint32_t section);
	void UpdateSounds();
	struct RunningEffect { uint32_t section, id; float frame; };
	std::vector<RunningEffect> effects; // whose times did not all pass. TODO: checkpoints don't keep them
	void UpdateEffects(float seconds);
	void CallScript(const dtp::HitEffect& effect, const dtp::HitEffect::Part& part);
	void StartPart(uint32_t section, const dtp::HitEffect& effect, const dtp::HitEffect::Part& part);
	struct WantedObstacle { float scale[3], offset[3]; bool isWanted = false, exists = false; };
	std::vector<WantedObstacle> obstacles; // of each section
	void PlaceObstacles();
	bool ChangeLook(Instance *section, const dtp::UberObjectProp::LookChange& change);
	std::vector<uint8_t> highlightable; // whether each section can shine, which its steps change
	void MakeNoise(uint32_t section, const dtp::UberObjectProp::Action& action);
	uint32_t Setting(uint32_t id) const; // the bits of a number, from the level or the object
	void EndEffects(uint32_t section); // that others notice
	void TriggerLinked(uint32_t object, uint32_t trigger); // all of its sections
	bool IsHidden(cdc::VectorArg position, cdc::VectorArg direction, float distance);
	float AnimationLength(uint32_t section, uint32_t animation) override;
	int32_t RandomPercent() override;
	uint32_t HiddenGroups(uint32_t section) override;
	void SetHiddenGroups(uint32_t section, uint32_t groups) override;
	bool IsProtected() override;
	void Report(Missing what, uint32_t kind) override;
public:
	UberObjectComposite(Instance *instance, bool deferSectionInit);
	~UberObjectComposite() override;
	static UberObjectComposite *Get(Instance *instance); // null if it is something else
	std::shared_ptr<UberObjectState> const& GetState() { return state; }
	Instance *GetSection(uint32_t index); // null if there is no such section
	std::vector<std::vector<SectionMotion>> const& GetMotions() { return motions; }
	void RestoreMotions(std::vector<std::vector<SectionMotion>> const& saved); // of the same object
	void Process(float seconds);
	void UpdateHighlights(const dtp::HighlightSettings *settings, cdc::VectorArg position, cdc::VectorArg direction);
	std::vector<uint8_t> const& GetHighlightable() { return highlightable; }
	void RestoreHighlightable(std::vector<uint8_t> const& saved); // of the same object
	bool Hurt(uint32_t sectionId, float amount, uint32_t type, bool byPlayer); // false if that is not one of its sections
	bool FindTarget(cdc::VectorArg position, cdc::VectorArg direction, UberObjectTarget& target); // if it is closer
	void Use(uint32_t section, int32_t transition);
	void CreateSections(Instance *instance);
	Instance *CreateSectionInstance(Instance *instance, dtp::UberObjectProp::SectionProp *info, uint32_t index);
};

class UberObjectSection : public ObjState {
	std::weak_ptr<UberObjectState> state; // of the composite, which can go first
	uint32_t index;
public:
	~UberObjectSection() override;
	UberObjectSection(Instance *instance, UberObjectComposite *composite, dtp::UberObjectProp::SectionProp *info, uint32_t index);
};
