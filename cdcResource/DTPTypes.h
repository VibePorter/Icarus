#pragma once
#include "DTPDataSection.h"
#include <type_traits>

struct LogicInputBlob;
struct DeferredRenderingExtraData;
namespace dtp {
struct Pickup;
struct Objective;
struct Mission;
struct IntermediateMesh;
struct Keycode;
struct ScaleformScreen;
struct Newspaper;
struct IReader;
struct EMail;
struct EMailPicture;
struct GfxVideo;
struct Tutorial;
struct InputMap;
struct HudGroups;
struct TvProgram;
struct TvShow;
struct Scenario;
struct Augmentation;
struct AugmentationUpgrade;
struct NpcSettings;
struct WeaponSettings;
struct CameraShake;
struct HitEffects;
struct HitEffect;
struct ParticleKinds;
struct LightColors;
struct LightRotations;
}

namespace cdc {

struct NativeSmartInit;
struct NativeAction;
struct SequencerGraph;
struct Conversation;
struct Occupation;

#ifdef ICARUS_NATIVE_RESOURCES
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, LogicInputBlob*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::Pickup*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::Objective*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::Mission*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::IntermediateMesh*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::Keycode*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::ScaleformScreen*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::Newspaper*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::IReader*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::EMail*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::EMailPicture*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::GfxVideo*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::Tutorial*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::InputMap*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::HudGroups*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::TvProgram*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::TvShow*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::Scenario*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::Augmentation*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::AugmentationUpgrade*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::NpcSettings*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::WeaponSettings*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::CameraShake*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::HitEffects*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::HitEffect*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::ParticleKinds*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::LightColors*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, dtp::LightRotations*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, NativeSmartInit*); // of a game variable
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, DeferredRenderingExtraData*); // of an effect, in IntroExtraDataConvert.cpp
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, NativeAction*);
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, SequencerGraph*); // in SequencerData.cpp
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, Conversation*); // in ConversationData.cpp
std::shared_ptr<void> convertDtp(const SectionRecord&, uintptr_t, Occupation*); // in OccupationData.cpp
#endif

template<class T>
T *getDtp(uint32_t id) {
#ifdef ICARUS_NATIVE_RESOURCES
	// Meshes, pickups, lights and particles can refer to runtime objects supplied by the
	// particular DRM that established the relocation.
	constexpr bool borrowsRuntimeObjects = std::is_same_v<T, dtp::IntermediateMesh> || std::is_same_v<T, dtp::Pickup> ||
		std::is_same_v<T, DeferredRenderingExtraData> || std::is_same_v<T, dtp::ParticleKinds>;
	return static_cast<T*>(DTPDataSection::getConverted(id,
		[](const SectionRecord& record, uintptr_t address) {
			return convertDtp(record, address, static_cast<T*>(nullptr));
		}, borrowsRuntimeObjects));
#else
	return static_cast<T*>(DTPDataSection::getPointer(id));
#endif
}

}
