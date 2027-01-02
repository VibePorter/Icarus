#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "cdcRender/RhiGeometry.h"

// What the second renderer draws with. It works like the parts of DX11 that the engine uses: state is set piece by
// piece and then drawn with, and the order of the calls is all that counts. Vulkan is the only backend (rhi/vulkan).
//
// Everything here belongs to one thread. Objects are counted and start at one; the device must outlive them. Objects
// that are bound or that the GPU still uses stay alive by themselves.

namespace cdc::rhi {

// The numbers are those of DXGI_FORMAT, which is what the game's data and the engine use.
enum class Format : uint32_t {
	Unknown = 0,
	RGBA32Float = 2, RGBA32Uint = 3, RGB32Float = 6,
	RGBA16Float = 10, RGBA16Unorm = 11, RGBA16Uint = 12, RGBA16Snorm = 13, RGBA16Sint = 14, RG32Float = 16,
	RGB10A2Unorm = 24, RGB10A2Uint = 25, RG11B10Float = 26,
	RGBA8Unorm = 28, RGBA8UnormSrgb = 29, RGBA8Uint = 30, RGBA8Snorm = 31,
	RG16Float = 34, RG16Unorm = 35, RG16Uint = 36, RG16Snorm = 37, RG16Sint = 38,
	D32Float = 40, R32Float = 41, R32Uint = 42,
	D24S8Typeless = 44, D24S8 = 45, // depth and stencil; both names mean the same
	RG8Unorm = 49, RG8Uint = 50,
	D16Typeless = 53, R16Float = 54, D16 = 55, R16Unorm = 56, R16Uint = 57,
	R8Unorm = 61, R8Uint = 62, A8Unorm = 65,
	BC1Unorm = 71, BC1UnormSrgb = 72, BC2Unorm = 74, BC2UnormSrgb = 75, BC3Unorm = 77, BC3UnormSrgb = 78,
	BC4Unorm = 80, BC5Unorm = 83,
	B5G6R5Unorm = 85, B5G5R5A1Unorm = 86, BGRA8Unorm = 87, BGRA8UnormSrgb = 91
};

bool IsDepth(Format format);
// Bytes of a row of texels, and of blocks for compressed formats. Zero for formats that can't be filled.
uint32_t RowBytes(Format format, uint32_t width);
uint32_t RowCount(Format format, uint32_t height);

class Object {
public:
	void AddRef() { ++m_count; }
	uint32_t Release() {
		const uint32_t left = --m_count;
		if (!left) delete this;
		return left;
	}
	Object(const Object&) = delete;
	Object& operator=(const Object&) = delete;
protected:
	Object() = default;
	virtual ~Object() = default;
private:
	uint32_t m_count = 1;
};

template<typename T>
class Ref {
public:
	Ref() = default;
	Ref(std::nullptr_t) {}
	Ref(const Ref& other) : Ref(Share(other.m_object)) {}
	Ref(Ref&& other) noexcept : m_object(std::exchange(other.m_object, nullptr)) {}
	~Ref() { if (m_object) m_object->Release(); }
	Ref& operator=(Ref other) noexcept { std::swap(m_object, other.m_object); return *this; }

	static Ref Own(T *object) { Ref ref; ref.m_object = object; return ref; } // takes over the caller's count
	static Ref Share(T *object) { if (object) object->AddRef(); return Own(object); }

	T *Get() const { return m_object; }
	T *operator->() const { return m_object; }
	explicit operator bool() const { return m_object; }
private:
	T *m_object = nullptr;
};

enum class BufferUse : uint8_t { Vertex, Index, Constant };

class Buffer : public Object {
public:
	BufferUse Use() const { return m_use; }
	uint32_t Size() const { return m_size; }
protected:
	Buffer(BufferUse use, uint32_t size) : m_use(use), m_size(size) {}
	BufferUse m_use;
	uint32_t m_size;
};

struct TextureDesc {
	uint32_t width = 1, height = 1;
	uint32_t depth = 1; // more than one is a volume
	uint32_t layers = 1; // six are a cube map
	uint32_t mips = 1;
	uint32_t samples = 1;
	Format format = Format::Unknown;
	bool target = false; // can be drawn to, as depth if the format is one
	bool storage = false; // compute shaders can write it, if the system can do that with the format
};

struct TextureData { // of one mip level of one layer
	const void *data = nullptr;
	uint32_t rowBytes = 0; // from one row to the next; zero if they follow each other directly
};

class Texture : public Object {
public:
	const TextureDesc& Desc() const { return m_desc; }
protected:
	explicit Texture(const TextureDesc& desc) : m_desc(desc) {}
	TextureDesc m_desc;
};

enum class Stage : uint8_t { Vertex, Pixel, Compute };
constexpr uint32_t kStages = 3;

class Shader : public Object {
public:
	Stage GetStage() const { return m_stage; }
protected:
	explicit Shader(Stage stage) : m_stage(stage) {}
	Stage m_stage;
};

struct VertexAttribute {
	const char *semantic = "";
	uint32_t semanticIndex = 0;
	Format format = Format::Unknown;
	uint32_t slot = 0;
	uint32_t offset = 0; // kAppend puts it right after the one before it
	bool perInstance = false;
	static constexpr uint32_t kAppend = UINT32_MAX;
};

class InputLayout : public Object {};

// The numbers of the enums below are those of DX11.
enum class Compare : uint8_t { Never = 1, Less, Equal, LessEqual, Greater, NotEqual, GreaterEqual, Always };
enum class StencilOp : uint8_t { Keep = 1, Zero, Replace, IncrementClamp, DecrementClamp, Invert, Increment, Decrement };
enum class Blend : uint8_t {
	Zero = 1, One, SrcColor, InvSrcColor, SrcAlpha, InvSrcAlpha, DestAlpha, InvDestAlpha, DestColor, InvDestColor,
	SrcAlphaSaturate, Factor = 14, InvFactor
};
enum class BlendOp : uint8_t { Add = 1, Subtract, ReverseSubtract, Min, Max };
enum class Cull : uint8_t { None = 1, Front, Back };

struct SamplerDesc {
	enum class Filter : uint8_t { Point, LinearMipPoint, Linear, Anisotropic };
	Filter filter = Filter::Point;
	uint8_t anisotropy = 1;
	bool wrapU = false, wrapV = false, wrapW = false; // else the edge goes on
	bool compare = false; // a depth comparison, with Less
	uint32_t Key() const {
		return uint32_t(filter) | anisotropy << 8 | wrapU << 16 | wrapV << 17 | wrapW << 18 | compare << 19;
	}
};

struct RasterState {
	Cull cull = Cull::Back;
	bool frontCounterClockwise = false;
	int32_t depthBias = 0;
	float depthBiasClamp = 0, slopeScaledDepthBias = 0;
};

struct StencilSide {
	StencilOp fail = StencilOp::Keep, depthFail = StencilOp::Keep, pass = StencilOp::Keep;
	Compare compare = Compare::Always;
};

struct DepthStencilState {
	bool depth = true, depthWrite = true;
	Compare depthCompare = Compare::Less;
	bool stencil = false;
	uint8_t stencilReadMask = 0xFF, stencilWriteMask = 0xFF, stencilReference = 0;
	StencilSide front, back;
};

struct BlendState {
	bool enabled = false;
	Blend source = Blend::One, dest = Blend::Zero, sourceAlpha = Blend::One, destAlpha = Blend::Zero;
	BlendOp op = BlendOp::Add, opAlpha = BlendOp::Add;
	uint8_t writeMask = 15; // red 1, green 2, blue 4, alpha 8
	uint32_t Key() const {
		return !enabled ? uint32_t(writeMask) << 24 : 1u << 31 | uint32_t(writeMask) << 24 | uint32_t(source) << 20
			| uint32_t(dest) << 16 | uint32_t(sourceAlpha) << 12 | uint32_t(destAlpha) << 8 | uint32_t(op) << 4 | uint32_t(opAlpha);
	}
};

struct Viewport { float x = 0, y = 0, width = 0, height = 0, minDepth = 0, maxDepth = 1; }; // y goes down, as in DX11
struct Scissor { int32_t x = 0, y = 0; uint32_t width = 0, height = 0; };

// What a window shows. Its image can be drawn to and read at any time; presenting copies it to the window.
class Screen {
public:
	virtual ~Screen() = default;
	virtual Texture *Image() = 0; // another one after a resize
	virtual bool Resize(uint32_t width, uint32_t height) = 0;
	virtual bool Present(bool vsync) = 0;
};

class Device {
public:
	virtual ~Device() = default;

	// These return null if it isn't possible, and say why on stderr.
	// Static buffers can have parts replaced with UpdateBuffer. Dynamic ones are filled as a whole with Map and Unmap.
	virtual Buffer *CreateBuffer(BufferUse use, uint32_t size, const void *data, bool dynamic = false) = 0;
	// `data` has the mip levels of the first layer, then those of the next
	virtual Texture *CreateTexture(const TextureDesc& desc, const TextureData *data = nullptr) = 0;
	virtual Shader *CreateShader(Stage stage, const void *dxbc, size_t size) = 0;
	// Takes the attributes' numbers from the vertex shader
	virtual InputLayout *CreateInputLayout(const VertexAttribute *attributes, uint32_t count, const void *dxbc, size_t size) = 0;
	virtual std::unique_ptr<Screen> CreateScreen(void *window, uint32_t width, uint32_t height) = 0; // a HWND

	virtual void *Map(Buffer *buffer) = 0; // without what it held
	virtual void Unmap(Buffer *buffer) = 0;
	virtual void UpdateBuffer(Buffer *buffer, uint32_t offset, uint32_t size, const void *data) = 0;
	virtual void UpdateTexture(Texture *texture, uint32_t layer, uint32_t mip, const TextureData& data) = 0;
	// Waits for the GPU. The rows follow each other directly. First layer and mip level, no compressed formats.
	virtual bool ReadTexture(Texture *texture, std::vector<uint8_t>& bytes) = 0;

	virtual void SetTargets(Texture *color, Texture *depth, bool depthReadOnly = false) = 0;
	virtual void SetViewport(const Viewport& viewport) = 0;
	virtual void SetScissor(const Scissor *scissor) = 0; // null for none
	virtual void SetRasterState(const RasterState& state) = 0;
	virtual void SetDepthStencilState(const DepthStencilState& state) = 0;
	virtual void SetBlendState(const BlendState& state, const float *factors = nullptr) = 0;
	virtual void SetTopology(PrimitiveTopology topology) = 0;
	virtual void SetInputLayout(InputLayout *layout) = 0;
	virtual void SetVertexBuffer(uint32_t slot, Buffer *buffer, uint32_t stride, uint32_t offset = 0) = 0;
	virtual void SetIndexBuffer(Buffer *buffer) = 0; // 16 bit indices
	virtual void SetShader(Stage stage, Shader *shader) = 0;
	virtual void SetConstantBuffer(Stage stage, uint32_t slot, Buffer *buffer) = 0;
	// Reads as zero while it's also drawn to, and when there is none
	virtual void SetTexture(Stage stage, uint32_t slot, Texture *texture) = 0;
	virtual void SetSampler(Stage stage, uint32_t slot, const SamplerDesc& desc) = 0;
	virtual void SetStorage(uint32_t slot, Texture *texture) = 0; // for compute shaders
	virtual void ClearState() = 0; // unbinds everything

	virtual void ClearColor(Texture *texture, const float color[4]) = 0;
	virtual void ClearDepth(Texture *texture, bool depth, bool stencil, float depthValue, uint8_t stencilValue) = 0;
	virtual void Draw(uint32_t vertices, uint32_t firstVertex = 0) = 0;
	virtual void DrawIndexed(uint32_t indices, uint32_t firstIndex = 0, int32_t baseVertex = 0) = 0;
	virtual void Dispatch(uint32_t x, uint32_t y, uint32_t z) = 0;

	// Hands over what was recorded. Happens by itself when presenting, reading, or after many uploads.
	virtual void Flush() = 0;
	virtual void BeginMarker(const char *name) = 0;
	virtual void EndMarker() = 0;

	virtual const char *Name() const = 0;
	// Mistakes that the validation layer found. Always zero without it.
	virtual uint32_t ValidationErrors() const = 0;
};

// Null if the system has no suitable driver; `error` says what is missing. With `validate` it looks for the Vulkan
// SDK's validation layer and goes on without it if there is none.
std::unique_ptr<Device> CreateVulkanDevice(std::string& error, bool validate = false);

}
