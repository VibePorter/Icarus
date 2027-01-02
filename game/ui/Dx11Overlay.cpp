#define NOMINMAX
#include "Dx11Overlay.h"
#include "config.h"
#include <cstring>
#include <d3d11.h>
#include "DisplayAdjustment.h"
#include "cdcRender/PCDX11RenderContext.h"
#include "cdcRender/PCDX11RenderDevice.h"
#include "cdcRender/surfaces/PCDX11RenderTarget.h"
#include "cdcRender/surfaces/PCDX11Texture.h"
#include "game/video/ComPtr.h"
#if ENABLE_IMGUI
#include "imgui/imgui.h"
#include "imgui/backends/imgui_impl_dx11.h"
#if (defined(_WIN32) && ENABLE_D3DCOMPILER) || defined(__APPLE__)
#define ICARUS_GPU_MENU 1
#include "Movie/Dx11MovieRenderer.h"
#endif
#endif

using icarus::video::ComPtr;

namespace {

// Any image with 8 bits per channel, as red, green, blue and alpha
bool readPixels(ID3D11DeviceContext *context, ID3D11Resource *resource, ScreenPixels& output) {
	ComPtr<ID3D11Device> device;
	ComPtr<ID3D11Texture2D> source, staging;
	if (!resource || FAILED(resource->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(source.GetAddressOf()))))
		return false;
	context->GetDevice(&device);
	D3D11_TEXTURE2D_DESC desc;
	source->GetDesc(&desc);
	const bool blueFirst = desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM;
	if (desc.SampleDesc.Count != 1 || (desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM &&
		desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB && !blueFirst))
		return false;
	desc.Usage = D3D11_USAGE_STAGING;
	desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	desc.BindFlags = 0;
	desc.MiscFlags = 0;
	if (FAILED(device->CreateTexture2D(&desc, nullptr, &staging)))
		return false;
	context->CopyResource(staging.Get(), source.Get());
	D3D11_MAPPED_SUBRESOURCE mapped;
	if (FAILED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
		return false;
	output.width = desc.Width;
	output.height = desc.Height;
	output.rgba.resize(size_t(desc.Width) * desc.Height * 4);
	for (uint32_t y = 0; y < desc.Height; y++) {
		uint8_t *row = output.rgba.data() + size_t(y) * desc.Width * 4;
		std::memcpy(row, static_cast<const uint8_t*>(mapped.pData) + size_t(y) * mapped.RowPitch, size_t(desc.Width) * 4);
		for (uint32_t x = 0; blueFirst && x < desc.Width; x++)
			std::swap(row[4 * x], row[4 * x + 2]);
	}
	context->Unmap(staging.Get(), 0);
	return true;
}

class Dx11Picture final : public Picture {
	ComPtr<ID3D11DeviceContext> context;
	ComPtr<ID3D11Texture2D> texture; // null if it can't be written
	uint32_t width = 0, height = 0;
public:
	ComPtr<ID3D11ShaderResourceView> view;

	Dx11Picture(ID3D11DeviceContext *context, ID3D11ShaderResourceView *view) { this->context = context; this->view = view; }
	Dx11Picture(ID3D11DeviceContext *context, uint32_t width, uint32_t height) : width(width), height(height) {
		this->context = context;
		ComPtr<ID3D11Device> device;
		context->GetDevice(&device);
		D3D11_TEXTURE2D_DESC desc {};
		desc.Width = width;
		desc.Height = height;
		desc.MipLevels = desc.ArraySize = 1;
		desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		desc.SampleDesc.Count = 1;
		desc.Usage = D3D11_USAGE_DYNAMIC;
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
		if (SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &texture)))
			device->CreateShaderResourceView(texture.Get(), nullptr, &view);
	}
	void *ForImGui() override { return view.Get(); }
	bool Write(const uint8_t *pixels) override {
		D3D11_MAPPED_SUBRESOURCE mapped;
		if (!texture || FAILED(context->Map(texture.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
			return false;
		for (uint32_t y = 0; y < height; y++)
			std::memcpy(static_cast<uint8_t*>(mapped.pData) + size_t(y) * mapped.RowPitch, pixels + size_t(y) * width * 4, size_t(width) * 4);
		context->Unmap(texture.Get(), 0);
		return true;
	}
	bool Read(std::vector<uint8_t>& pixels) override {
		ComPtr<ID3D11Resource> resource;
		view->GetResource(&resource);
		ScreenPixels read;
		if (!readPixels(context.Get(), resource.Get(), read))
			return false;
		pixels = std::move(read.rgba);
		return true;
	}
};

class Dx11PictureTexture final : public PictureTexture, cdc::PCDX11Texture {
	PicturePtr picture;
	ComPtr<ID3D11Resource> resource;
public:
	Dx11PictureTexture(cdc::PCDX11RenderDevice *device) : PCDX11Texture(device) { shape = cdc::kTextureClass2D; }
	cdc::TextureMap *Map() override { return this; }
	void Show(Picture *next) override {
		if (picture.Get() == next)
			return;
		picture.Share(next);
		resource.Reset();
		if (next)
			static_cast<Dx11Picture*>(next)->view->GetResource(&resource);
	}
	ID3D11Resource *getTextureResource() override { return resource.Get(); }
	ID3D11ShaderResourceView *createShaderResourceView() override {
		return picture ? static_cast<Dx11Picture*>(picture.Get())->view.Get() : nullptr;
	}
};

#if ICARUS_GPU_MENU
class Dx11Movie final : public icarus::movie::MovieRenderer {
	ComPtr<ID3D11DeviceContext> context;
	PicturePtr image;
public:
	icarus::movie::Dx11MovieRenderer renderer;

	Dx11Movie(ID3D11DeviceContext *context) { this->context = context; }
	bool Render(const icarus::movie::Dictionary& dictionary, const icarus::movie::StaticFrame& frame, std::string& error) override {
		return renderer.render(dictionary, frame, error);
	}
	void SetVideo(Picture *picture) override {
		renderer.setVideo(picture ? static_cast<Dx11Picture*>(picture)->view.Get() : nullptr);
	}
	Picture *Image() override {
		if (!image)
			image = PicturePtr(new Dx11Picture(context.Get(), renderer.image()));
		return image.Get();
	}
};
#endif

class Dx11Overlay final : public Overlay {
	cdc::PCDX11RenderDevice *renderDevice;
	ComPtr<ID3D11DeviceContext> context;
	ComPtr<ID3D11Device> device;
	icarus::ui::DisplayAdjustment adjustment;
public:
	Dx11Overlay(cdc::PCDX11RenderDevice *renderDevice) : renderDevice(renderDevice) {
		context = renderDevice->getD3DDeviceContext();
		context->GetDevice(&device);
	}
#if ENABLE_IMGUI
	bool StartImGui() override { return ImGui_ImplDX11_Init(device.Get(), context.Get()); }
	void NewImGuiFrame() override { ImGui_ImplDX11_NewFrame(); }
	void DrawImGui(ImDrawData *data) override { ImGui_ImplDX11_RenderDrawData(data); }
	void StopImGui() override { ImGui_ImplDX11_Shutdown(); }
#else
	bool StartImGui() override { return false; }
	void NewImGuiFrame() override {}
	void DrawImGui(ImDrawData*) override {}
	void StopImGui() override {}
#endif
	PicturePtr CreatePicture(uint32_t width, uint32_t height) override {
		auto *picture = new Dx11Picture(context.Get(), width, height);
		PicturePtr owned(picture);
		return picture->view ? owned : PicturePtr();
	}
	std::unique_ptr<PictureTexture> CreateTexture() override { return std::make_unique<Dx11PictureTexture>(renderDevice); }
	std::unique_ptr<icarus::movie::MovieRenderer> CreateMovieRenderer(
		const icarus::movie::MovieFile& movie, const icarus::movie::RasterAssets& assets, std::string& error) override
	{
		error.clear();
#if ICARUS_GPU_MENU
		auto created = std::make_unique<Dx11Movie>(context.Get());
		if (created->renderer.initialize(context.Get(), movie, assets, error))
			return created;
#endif
		return nullptr;
	}
	bool AdjustDisplay(double brightness, double contrast, std::string& error) override {
		return adjustment.apply(device.Get(), context.Get(), renderDevice->getRenderContextAny()->frameBuffer, brightness, contrast, error);
	}
	bool ReadScreen(ScreenPixels& screen) override {
		return readPixels(context.Get(), renderDevice->getRenderContextAny()->renderTarget2C->getTextureResource(), screen);
	}
};

}

std::unique_ptr<Overlay> CreateDx11Overlay(cdc::PCDX11RenderDevice *renderDevice) {
	return std::make_unique<Dx11Overlay>(renderDevice);
}
