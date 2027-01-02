#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "Picture.h"

struct ImDrawData;
namespace cdc {
class CommonRenderDevice;
class TextureMap;
}
namespace icarus::movie {
struct Dictionary;
struct MovieFile;
struct RasterAssets;
struct StaticFrame;

// Draws the frames of one movie into an image
class MovieRenderer {
public:
	virtual ~MovieRenderer() = default;
	virtual bool Render(const Dictionary& dictionary, const StaticFrame& frame, std::string& error) = 0;
	virtual void SetVideo(Picture *picture) = 0; // what the videos of the movie show, until the next call. Null for nothing
	virtual Picture *Image() = 0; // the same one for each frame
};
}

// Lets the materials of the scene use a picture
class PictureTexture {
public:
	virtual ~PictureTexture() = default;
	virtual cdc::TextureMap *Map() = 0;
	virtual void Show(Picture *picture) = 0;
};

struct ScreenPixels {
	uint32_t width = 0, height = 0;
	std::vector<uint8_t> rgba;
};

// What a renderer does over the scene: windows of ImGui, movies, videos. Everything that it makes has to be gone before it
class Overlay {
public:
	virtual ~Overlay() = default;

	virtual bool StartImGui() = 0; // with its context
	virtual void NewImGuiFrame() = 0;
	virtual void DrawImGui(ImDrawData *data) = 0;
	virtual void StopImGui() = 0;

	virtual PicturePtr CreatePicture(uint32_t width, uint32_t height) = 0;
	virtual std::unique_ptr<PictureTexture> CreateTexture() = 0;
	// Null without an error if this build can't, the movie player then draws into memory
	virtual std::unique_ptr<icarus::movie::MovieRenderer> CreateMovieRenderer(
		const icarus::movie::MovieFile& movie, const icarus::movie::RasterAssets& assets, std::string& error) = 0;

	// Both between the lists of the frame and its presentation. The options of the same name
	virtual bool AdjustDisplay(double brightness, double contrast, std::string& error) = 0;
	virtual bool ReadScreen(ScreenPixels& screen) = 0;
};

// Of the renderer that runs, once it has started its frames
std::unique_ptr<Overlay> CreateOverlay(cdc::CommonRenderDevice *renderDevice);
