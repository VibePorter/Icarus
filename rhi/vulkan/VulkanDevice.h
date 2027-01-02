#pragma once
#include <array>
#include <functional>
#include <map>
#include <unordered_map>
#include "Memory.h"
#include "VulkanApi.h"
#include "rhi/Rhi.h"
#include "rhi/ShaderTranslator.h"

namespace cdc::rhi::vulkan {

class VulkanDevice;
class VulkanScreen;

constexpr uint32_t kVertexSlots = 4; // one more is used for attributes that a mesh doesn't have
constexpr uint32_t kTextureSlots = 32, kStorageSlots = 8;

struct Slice { // of the memory that one batch fills
	VkBuffer buffer = VK_NULL_HANDLE;
	VkDeviceSize offset = 0;
	char *mapped = nullptr;
};

class VulkanBuffer final : public Buffer {
public:
	VulkanBuffer(VulkanDevice& device, BufferUse use, uint32_t size) : Buffer(use, size), m_device(device) {}
	~VulkanBuffer() override;

	VulkanDevice& m_device;
	VkBuffer buffer = VK_NULL_HANDLE; // static ones only
	Allocation memory;
	uint64_t usedBy = 0; // the last batch that drew with it
	// A dynamic buffer keeps its bytes, and each batch that uses them gets a copy
	bool dynamic = false;
	std::vector<char> bytes, next;
	Slice slice;
	uint64_t sliceOf = 0; // the batch
};

// What an image is used for, which decides its layout
enum class ImageUse : uint8_t { None, Sampled, Color, Depth, DepthRead, Storage, CopyFrom, CopyTo, Present };

class VulkanTexture final : public Texture {
public:
	VulkanTexture(VulkanDevice& device, const TextureDesc& desc) : Texture(desc), m_device(device) {}
	~VulkanTexture() override;

	VulkanDevice& m_device;
	VkImage image = VK_NULL_HANDLE;
	Allocation memory;
	VkFormat format = VK_FORMAT_UNDEFINED;
	VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
	VkImageView sampledView = VK_NULL_HANDLE, targetView = VK_NULL_HANDLE, storageView = VK_NULL_HANDLE;
	bool blendable = false;
	ImageUse use = ImageUse::None;
	uint64_t usedBy = 0;
};

class VulkanShader final : public Shader {
public:
	VulkanShader(VulkanDevice& device, Stage stage) : Shader(stage), m_device(device) {}
	~VulkanShader() override;

	VulkanDevice& m_device;
	uint64_t id = 0; // never used again, unlike a pointer
	VkShaderModule module = VK_NULL_HANDLE;
	VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
	std::vector<ShaderRegister> registers;
	std::vector<ShaderInput> inputs; // of a vertex shader
	// Compute shaders have a single pipeline
	VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
	VkPipeline pipeline = VK_NULL_HANDLE;
};

class VulkanInputLayout final : public InputLayout {
public:
	uint64_t id = 0;
	struct Attribute { std::string semantic; uint32_t index, slot, offset; VkFormat format; bool perInstance; };
	std::vector<Attribute> attributes;
};

struct PipelineKey {
	uint64_t vertex = 0, pixel = 0, layout = 0;
	uint32_t blend = 0;
	VkFormat color = VK_FORMAT_UNDEFINED, depth = VK_FORMAT_UNDEFINED;
	uint8_t samples = 1, topology = 0, pad[2]{};
	bool operator==(const PipelineKey&) const = default;
};
struct PipelineKeyHash {
	size_t operator()(const PipelineKey& key) const {
		uint64_t h = 0xCBF29CE484222325;
		for (uint64_t part : {key.vertex, key.pixel, key.layout, uint64_t(key.blend) << 32 | key.color,
				uint64_t(key.depth) << 32 | uint32_t(key.samples) << 8 | key.topology})
			h = (h ^ part) * 0x100000001B3, h ^= h >> 29;
		return size_t(h);
	}
};
struct Pipeline {
	VkPipeline pipeline = VK_NULL_HANDLE;
	VkPipelineLayout layout = VK_NULL_HANDLE;
};

// Commands that go to the GPU together, with all that they need until they're done
struct Batch {
	VkCommandPool pool = VK_NULL_HANDLE;
	VkCommandBuffer uploads = VK_NULL_HANDLE; // runs before `commands`
	VkCommandBuffer commands = VK_NULL_HANDLE;
	VkFence fence = VK_NULL_HANDLE;
	VkSemaphore acquired = VK_NULL_HANDLE; // an image of a window
	bool submitted = false;
	struct Chunk { VkBuffer buffer; Allocation memory; VkDeviceSize size; };
	std::vector<Chunk> chunks; // filled one after another
	size_t chunk = 0;
	VkDeviceSize filled = 0; // of the current chunk
	VkDeviceSize total = 0;
	std::vector<VkDescriptorPool> descriptorPools;
	size_t descriptorPool = 0;
	std::vector<std::function<void()>> garbage;
};

class VulkanDevice final : public Device {
public:
	~VulkanDevice() override;
	bool Init(std::string& error, bool validate);

	Buffer *CreateBuffer(BufferUse use, uint32_t size, const void *data, bool dynamic) override;
	Texture *CreateTexture(const TextureDesc& desc, const TextureData *data) override;
	Shader *CreateShader(Stage stage, const void *dxbc, size_t size) override;
	InputLayout *CreateInputLayout(const VertexAttribute *attributes, uint32_t count, const void *dxbc, size_t size) override;
	std::unique_ptr<Screen> CreateScreen(void *window, uint32_t width, uint32_t height) override;

	void *Map(Buffer *buffer) override;
	void Unmap(Buffer *buffer) override;
	void UpdateBuffer(Buffer *buffer, uint32_t offset, uint32_t size, const void *data) override;
	void UpdateTexture(Texture *texture, uint32_t layer, uint32_t mip, const TextureData& data) override;
	bool ReadTexture(Texture *texture, std::vector<uint8_t>& bytes) override;

	void SetTargets(Texture *color, Texture *depth, bool depthReadOnly) override;
	void SetViewport(const Viewport& viewport) override;
	void SetScissor(const Scissor *scissor) override;
	void SetRasterState(const RasterState& state) override;
	void SetDepthStencilState(const DepthStencilState& state) override;
	void SetBlendState(const BlendState& state, const float *factors) override;
	void SetTopology(PrimitiveTopology topology) override;
	void SetInputLayout(InputLayout *layout) override;
	void SetVertexBuffer(uint32_t slot, Buffer *buffer, uint32_t stride, uint32_t offset) override;
	void SetIndexBuffer(Buffer *buffer) override;
	void SetShader(Stage stage, Shader *shader) override;
	void SetConstantBuffer(Stage stage, uint32_t slot, Buffer *buffer) override;
	void SetTexture(Stage stage, uint32_t slot, Texture *texture) override;
	void SetSampler(Stage stage, uint32_t slot, const SamplerDesc& desc) override;
	void SetStorage(uint32_t slot, Texture *texture) override;
	void ClearState() override;

	void ClearColor(Texture *texture, const float color[4]) override;
	void ClearDepth(Texture *texture, bool depth, bool stencil, float depthValue, uint8_t stencilValue) override;
	void Draw(uint32_t vertices, uint32_t firstVertex) override;
	void DrawIndexed(uint32_t indices, uint32_t firstIndex, int32_t baseVertex) override;
	void Dispatch(uint32_t x, uint32_t y, uint32_t z) override;

	void Flush() override { Submit(nullptr); }
	void BeginMarker(const char *name) override;
	void EndMarker() override;
	const char *Name() const override { return m_properties.deviceName; }
	uint32_t ValidationErrors() const override { return m_validationErrors; }

	// For the backend's own classes
	VkInstance Instance() const { return m_instance; }
	VkPhysicalDevice Physical() const { return m_physical; }
	VkDevice Handle() const { return m_device; }
	VkQueue Queue() const { return m_queue; }
	uint32_t Family() const { return m_family; }
	Batch& Current() { return m_batches[m_serial % m_batches.size()]; }
	VkCommandBuffer Commands() { return Current().commands; }
	void Later(std::function<void()> release); // when the GPU is done with the current batch
	void EndRendering();
	void Use(VkCommandBuffer commands, VulkanTexture& texture, ImageUse use);
	struct Presenting { VkSemaphore acquired, rendered; };
	bool Submit(const Presenting *presenting);
	void WaitIdle();
	bool MakeBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags required,
		VkMemoryPropertyFlags preferred, VkBuffer& buffer, Allocation& memory);
	void FreeBuffer(VkBuffer buffer, const Allocation& memory);
	void FreeImage(VkImage image, const Allocation& memory);
	void Forget(const VulkanShader& shader); // what was made from it

private:
	struct StageState {
		Ref<VulkanShader> shader;
		std::array<Ref<VulkanBuffer>, kConstantBuffers> constants;
		std::array<Ref<VulkanTexture>, kTextureSlots> textures;
		std::array<VkSampler, kSamplers> samplers{};
		bool dirty = true; // the descriptors
		VkDescriptorSet set = VK_NULL_HANDLE;
	};

	bool CreateDevice(std::string& error);
	bool CreateBatches();
	void StartBatch();
	Slice Reserve(VkDeviceSize size, VkDeviceSize alignment);
	void AfterUpload();
	void RunGarbage(Batch& batch);
	VkSampler FindSampler(const SamplerDesc& desc);
	VkImageView CreateView(VulkanTexture& texture, VkImageUsageFlags usage);
	void CopyIn(VkCommandBuffer commands, VulkanTexture& texture, uint32_t layer, uint32_t mip, const TextureData& data);
	VulkanTexture *Readable(Stage stage, uint32_t slot, ImageUse& use);
	Slice& SliceOf(VulkanBuffer& buffer);
	bool PrepareImages(Stage stage);
	bool Prepare(bool indexed);
	void ClearPass(VulkanTexture& texture, VkAttachmentLoadOp depth, VkAttachmentLoadOp stencil, const VkClearValue& value);
	void BeginRendering();
	void SetStates();
	const Pipeline *FindPipeline();
	VkPipeline CreatePipeline(const PipelineKey& key, VkPipelineLayout layout);
	VkPipelineLayout FindLayout(VkDescriptorSetLayout vertex, VkDescriptorSetLayout pixel);
	bool Describe(Stage stage);
	void AllDirty();

	VkInstance m_instance = VK_NULL_HANDLE;
	VkDebugUtilsMessengerEXT m_messenger = VK_NULL_HANDLE;
	VkPhysicalDevice m_physical = VK_NULL_HANDLE;
	VkPhysicalDeviceProperties m_properties{};
	VkDevice m_device = VK_NULL_HANDLE;
	VkQueue m_queue = VK_NULL_HANDLE;
	uint32_t m_family = 0;
	uint32_t m_validationErrors = 0;
	Memory m_memory;
	VkPipelineCache m_pipelineCache = VK_NULL_HANDLE;
	VkFormat m_depthStencilFormat = VK_FORMAT_D24_UNORM_S8_UINT;
	VkDescriptorSetLayout m_emptySet = VK_NULL_HANDLE;
	VulkanBuffer *m_zeros = nullptr;
	uint64_t m_nextId = 1;

	std::array<Batch, 3> m_batches;
	uint64_t m_serial = 3; // of the batch that's being recorded, so that zero is none
	std::unordered_map<uint32_t, VkSampler> m_samplers;
	std::unordered_map<PipelineKey, Pipeline, PipelineKeyHash> m_pipelines;
	std::map<std::pair<VkDescriptorSetLayout, VkDescriptorSetLayout>, VkPipelineLayout> m_layouts;

	// What was set
	std::array<StageState, kStages> m_stages;
	std::array<Ref<VulkanTexture>, kStorageSlots> m_storages;
	Ref<VulkanTexture> m_color, m_depth;
	bool m_depthReadOnly = false;
	Viewport m_viewport;
	Scissor m_scissor;
	bool m_hasScissor = false;
	RasterState m_raster;
	DepthStencilState m_depthStencil;
	BlendState m_blend;
	float m_blendFactors[4] = {1, 1, 1, 1};
	PrimitiveTopology m_topology = PrimitiveTopology::TriangleList;
	Ref<VulkanInputLayout> m_layout;
	struct Vertices { Ref<VulkanBuffer> buffer; uint32_t stride = 0, offset = 0; };
	std::array<Vertices, kVertexSlots> m_vertices;
	Ref<VulkanBuffer> m_indices;

	// What of it the command buffer doesn't have yet
	bool m_rendering = false;
	uint64_t m_imageChanges = 1, m_imagesSeen = 0; // how often images changed their use, and when draws last looked
	bool m_pipelineDirty = true, m_statesDirty = true, m_viewportDirty = true, m_verticesDirty = true, m_indicesDirty = true;
	const Pipeline *m_pipeline = nullptr;
	VkPipelineLayout m_boundLayout = VK_NULL_HANDLE;
	VkSampler m_plainSampler = VK_NULL_HANDLE;
};

VkFormat FormatOf(Format format);

}
