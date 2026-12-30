#include "ObjectComponent.h"
#include "ObjectManager.h"
#include "cdcWorld/GameTracker.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstncG2.h"

namespace cdc {

// ObjectManager *g_objectManager;

// called from Instance::InitCommonComponents
void ObjectComponent::SetProcessFunctions() { // 0x4ED0D0
	m_familyId = m_instance->objectFamilyId;
	auto& families = g_objectManager->m_familyMap;
	if (auto it = families.find(m_familyId); it != families.end())
		m_family = it->second;
}

// called from Instance::InitCommonComponents
bool ObjectComponent::InstanceInit(bool unknown) {
	// TODO
	if (unknown)
		SetProcessFunctions(); // TODO: family 2 for some instances
	g_objectManager->preInit(m_instance, &gameTrackerX); // calls GameAdditionalPreInit
	G2Instance_SetTransformsToIdentity(m_instance);
	if (m_family.init)
		m_family.init(m_instance, &gameTrackerX);
	// TODO
	g_objectManager->postInit(m_instance, &gameTrackerX);// calls GameAdditionalPostInit
	// TODO
	return true;
}

bool ObjectComponent::InstanceUninit(bool unknown) {
	if (m_family.uninit)
		m_family.uninit(m_instance, &gameTrackerX);
	g_objectManager->uninit(m_instance, &gameTrackerX); // calls GameAdditionalUninit
	// TODO
	return true;
}

}
