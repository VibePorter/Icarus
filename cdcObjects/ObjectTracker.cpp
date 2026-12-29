#include <cstring>
#include "ObjectManager.h"
#include "cdcResource/ResolveObject.h"

// Object slot bookkeeping, separate from ObjectManager.cpp so that it does not
// depend on rendering, instances or the UI.

namespace cdc {

void ObjectTracker::increaseCountOnResolveObject() {
	if (resolveObject)
		resolveObject->m_ref++;
}

ObjectTracker objects[604];

ObjectManager *g_objectManager = nullptr;

ObjectManager::ObjectManager() {
	memset(objects, 0, sizeof(objects));
}

ObjectTracker *getByObjectListIndex(uint32_t objectListIndex) {
	for (uint32_t i = 0; i < 604; i++)
		if (objects[i].state != 0 && objects[i].objectListIndex == objectListIndex)
			return objects + i;

	return nullptr;
}

ObjectTracker *allocObjectSlot(int32_t id, uint16_t state) {
	if (!g_objectManager || !g_objectManager->objectList)
		return nullptr;
	if (id <= 0 || uint32_t(id) > g_objectManager->objectList->count)
		return nullptr;

	uint32_t i = 0;
	while (i < 604 && objects[i].state) i++;
	if (i == 604)
		return nullptr;

	ObjectTracker *obj = &objects[i];
	obj->state = state;
	obj->objectListIndex = id;
	obj->name = nullptr;
	obj->refCount = 1;
	obj->resolveObject = nullptr;
	obj->debugHide = false;

	g_objectManager->objectList->entries[id-1].slot = i;

	return obj;
}

void freeObjectSlot(ObjectTracker *ot) {
	g_objectManager->objectList->entries[ot->objectListIndex-1].slot = ~0u;
	ot->resolveObject = nullptr;
	ot->objBlob = nullptr;
	ot->refCount = 0;
	ot->state = 0;
}

void objectCancelCallback(ObjectTracker *ot, ResolveObject *ro) {
	// The request is going away. Another DRM may still own the loaded object.
	ResolveObject *held = ot->resolveObject;
	ot->resolveObject = nullptr;
	if (ot->state == 1)
		freeObjectSlot(ot);
	// A failed request can no longer be reached through the tracker, so drop
	// the tracker's reference. ResolveObject::fail holds its own during this call.
	if (held == ro && ro->failed)
		ro->Release();
}

}
