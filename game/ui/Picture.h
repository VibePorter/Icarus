#pragma once
#include <cstdint>
#include <vector>

// An image of the renderer for what is drawn over the scene: movies, videos and device screens.
// It is shared, whoever keeps it calls AddRef and Release. It must not outlive the renderer.
class Picture {
	uint32_t users = 1;
protected:
	virtual ~Picture() = default;
public:
	Picture() = default;
	Picture(const Picture&) = delete;
	Picture& operator=(const Picture&) = delete;
	void AddRef() { ++users; }
	void Release() { if (!--users) delete this; }

	virtual void *ForImGui() = 0; // for ImGui::Image
	// The whole image, rows of red, green, blue and alpha with a byte each. Only of those from Overlay::CreatePicture
	virtual bool Write(const uint8_t *pixels) = 0;
	virtual bool Read(std::vector<uint8_t>& pixels) = 0; // slow
};

// Keeps one
class PicturePtr {
	Picture *picture = nullptr;
public:
	PicturePtr() = default;
	explicit PicturePtr(Picture *owned) : picture(owned) {} // takes it over
	PicturePtr(const PicturePtr& other) { Share(other.picture); }
	PicturePtr(PicturePtr&& other) noexcept : picture(other.picture) { other.picture = nullptr; }
	~PicturePtr() { Reset(); }
	PicturePtr& operator=(PicturePtr other) noexcept {
		Picture *old = picture;
		picture = other.picture;
		other.picture = old;
		return *this;
	}
	void Share(Picture *other) {
		if (other)
			other->AddRef();
		Reset();
		picture = other;
	}
	void Reset() {
		if (Picture *old = picture) {
			picture = nullptr;
			old->Release();
		}
	}
	Picture *Get() const { return picture; }
	Picture *operator->() const { return picture; }
	explicit operator bool() const { return picture != nullptr; }
};
