#include <cstdio>
#include "DRM.h"
#include "Resolve.h"
#include "ResolveObject.h"
#include "ResolveSection.h"

namespace cdc {

static_assert(sizeof(void*) == 4, "Full engine handlers still require x86 payloads");

void Resolve::Create() {
	// TODO
	ResolveSection::Create();
	// TODO
}

void Resolve::Destroy() {
	// TODO
	ResolveSection::Destroy();
	// TODO
}

int32_t Resolve::Release(ResolveObject*& pObject) {
	// TODO: interact with StreamDeferredManager
	if (pObject != nullptr)
		if (auto ref = pObject->Release(); ref == 0)
			return pObject = nullptr, ref;

	return 0;
}

int32_t Resolve::GetRefCount(ResolveObject *pObject) {
	return pObject ? pObject->m_ref : -1;
}

}
