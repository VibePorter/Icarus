#pragma once
#include <cstdint>
#include <memory>
#include <vector>
#include "cdc/dtp/objecttypes/uberobject.h"

namespace cdc {

struct SectionRecord;

// Properties of an uber object with native pointers
struct NativeUberObject {
	dtp::UberObjectProp prop {};
	std::vector<std::shared_ptr<void>> arrays; // that it refers to. Values of settings stay in the payload
};

// Returns false if a block leaves its section, or if a state has a transition of another section.
// Actions keep their first words but lose pointers. Indices aren't checked, see UberObjectState.h
bool convertUberObject(const SectionRecord& record, uintptr_t address, NativeUberObject& native);

}
