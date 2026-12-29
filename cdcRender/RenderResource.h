#pragma once
#include <cstdint>

namespace cdc {

struct SectionRecord;

class RenderResource {
public:
	virtual void resFree() = 0;
	virtual void resFill(void* src, uint32_t size, uint32_t offset) = 0;
	virtual char *resGetBuffer() = 0;
	virtual void resConstruct() = 0;
	virtual void resMethod10();
	virtual ~RenderResource() = 0;
	// Custom addition: resConstruct with access to the resolved pointer slots.
	// Return false to reject the whole DRM.
	virtual bool resConstructResolved(const SectionRecord& record, uint32_t section) {
		resConstruct();
		return true;
	}
};

}
