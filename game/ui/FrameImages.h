#pragma once
#include <vector>

// The images that ImGui draws in this frame. It only draws at the end of the frame and does not keep
// them, while what they belong to can be closed before that, for example a reader in the frame in
// which the player leaves it. Image is an ID3D11ShaderResourceView, which keeps its texture.
template<class Image>
class FrameImages {
	std::vector<Image*> images;
public:
	FrameImages() = default;
	FrameImages(const FrameImages&) = delete;
	FrameImages& operator=(const FrameImages&) = delete;
	~FrameImages() { Clear(); }

	static FrameImages& Get() {
		static FrameImages all;
		return all;
	}
	Image *Keep(Image *image) {
		if (image) {
			images.push_back(image);
			image->AddRef();
		}
		return image;
	}
	// When the frame is drawn, so before the next one begins
	void Clear() {
		for (Image *image : images)
			image->Release();
		images.clear();
	}
};
