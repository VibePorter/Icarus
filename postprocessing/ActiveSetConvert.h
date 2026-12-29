#pragma once
#include <cstdint>

namespace dtp { struct PPActiveSet; }

namespace cdc {

struct SectionRecord;

// Converts the serialized PPActiveSet at `address`. Its lists contain no pointers and stay in
// the payload, which must outlive the result. Returns false if one of them leaves its section.
bool convertActiveSet(const SectionRecord& record, uintptr_t address, dtp::PPActiveSet& out);

}
