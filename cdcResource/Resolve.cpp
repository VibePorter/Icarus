#include <cstdio>
#include "DRM.h"
#include "Resolve.h"
#include "ResolveObject.h"
#include "ResolveSection.h"

namespace cdc {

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
