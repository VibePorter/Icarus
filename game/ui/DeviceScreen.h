#pragma once
#include <cstdint>
#include <memory>
#include <vector>
#include "cdcObjects/ScreenView.h"

struct ID3D11ShaderResourceView;
class Instance;
namespace cdc {
class PCDX11RenderDevice;
class TextureMap;
}

// The screen of an object in the world while the player uses it: a movie on its model, the camera in front of it,
// and the mouse on it. Retail has a ScaleformTexture and CameraMode_Hacking (0x6A1C50) for that.
// TODO: in retail the mouse also turns that camera a bit
class DeviceScreen {
	class MovieTexture;
	std::unique_ptr<MovieTexture> texture;
	std::vector<cdc::MeshTriangle> triangles;
	ScreenCamera camera;
	CinematicView view;
	uint32_t section = 0; // id of the instance
	uint32_t cameraBone = 0;
	int32_t lookAtMarker = 0;
	bool open = false;

	void SetTexture(cdc::TextureMap *map);
	CinematicView Look(Instance *instance, float fov) const;
public:
	DeviceScreen();
	~DeviceScreen();
	// False if the object has no such screen or camera, then the movie has to be shown in another way
	bool Open(cdc::PCDX11RenderDevice *device, uint32_t object, uint32_t sectionIndex, float ownFov);
	void SetImage(ID3D11ShaderResourceView *image); // of the movie, which has to outlive the screen or the next image
	void Close(); // the camera goes back
	void Update(float seconds);
	void ResetCamera() { camera.Reset(); }
	bool IsOpen() const { return open; }
	const ScreenCamera& Camera() const { return camera; }
	// Where a place of the window is on the movie, all from 0,0 to 1,1
	bool Point(float aspect, float x, float y, float uv[2]) const;
};
