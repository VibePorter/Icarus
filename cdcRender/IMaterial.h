#pragma once
#include <cstdint>
#include <memory>

namespace cdc {

struct MaterialBlob;
struct NativeMaterial;

class IMaterial {
public:
	virtual void load(MaterialBlob*) = 0;
	virtual uint32_t GetId() = 0;
	virtual void Release() = 0;
	virtual void SetRenderPassMask(uint32_t mask, bool fading) = 0;
	virtual uint32_t GetRenderPassMask(bool fading) = 0;
	virtual ~IMaterial() = default;
#ifdef ICARUS_NATIVE_RESOURCES
	virtual void load(std::unique_ptr<NativeMaterial>) = 0;
#endif
};

}
