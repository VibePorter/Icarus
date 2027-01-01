#include <cstdio>
#include "DeviceScreen.h"
#include "cdcObjects/SectionPlace.h"
#include "cdcObjects/UberObject.h"
#include "cdcRender/CommonRenderModelInstance.h"
#include "cdcRender/PCDX11Material.h"
#include "cdcRender/PCDX11RenderDevice.h"
#include "cdcRender/RenderMesh.h"
#include "cdcRender/surfaces/PCDX11Texture.h"
#include "cdcWorld/cdcWorldTypes.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceDrawable.h"

// Lets materials use the image of a movie. The movie keeps the image
class DeviceScreen::MovieTexture : public cdc::PCDX11Texture {
public:
	ID3D11ShaderResourceView *image = nullptr;
	ID3D11Resource *resource = nullptr;

	MovieTexture(cdc::PCDX11RenderDevice *device) : PCDX11Texture(device) { shape = cdc::kTextureClass2D; }
	~MovieTexture() { SetImage(nullptr); }
	void SetImage(ID3D11ShaderResourceView *newImage) {
		if (image == newImage)
			return;
		if (resource)
			resource->Release();
		resource = nullptr;
		image = newImage;
		if (image)
			image->GetResource(&resource);
	}
	ID3D11Resource *getTextureResource() override { return resource; }
	ID3D11ShaderResourceView *createShaderResourceView() override { return image; }
};

DeviceScreen::DeviceScreen() = default;

DeviceScreen::~DeviceScreen() { Close(); }

void DeviceScreen::SetTexture(cdc::TextureMap *map) {
	Instance *instance = Instance::Find(section);
	auto *drawable = instance ? static_cast<cdc::InstanceDrawable*>(instance->instanceDrawable) : nullptr;
	if (drawable)
		for (auto *model : drawable->m_renderModelInstances)
			if (model) {
				model->SetInstanceTexture(~0u, 0, map); // the materials of screens have this one
				// Their shaders show this part of it, x and y of the corner and the size. Nothing but the
				// corner without it
				static_cast<cdc::CommonRenderModelInstance*>(model)->accessInstanceData()->instanceParams[0] =
					map ? cdc::Vector4{0.f, 0.f, 1.f, 1.f} : cdc::Vector4{};
			}
}

CinematicView DeviceScreen::Look(Instance *instance, float fov) const {
	const cdc::Matrix *bones = instance->GetTransformComponent().m_matrix;
	auto *model = instance->GetMeshComponent().GetBaseModel();
	if (!model || InstanceMarkers::Find(model, uint32_t(lookAtMarker)) == InstanceMarkers::none)
		return SCREEN_LookFrom(bones[cameraBone], fov);
	const cdc::Matrix place = SECTION_Point(model, dtp::UberObjectProp::SectionProp::AtMarker, lookAtMarker, bones);
	return SCREEN_LookAt(bones[cameraBone], {place.m[3][0], place.m[3][1], place.m[3][2], 1.f}, fov);
}

bool DeviceScreen::Open(cdc::PCDX11RenderDevice *device, uint32_t object, uint32_t sectionIndex, float ownFov) {
	Close();
	auto *prop = UBEROBJECT_GetSectionProp(object, sectionIndex, section);
	Instance *instance = prop ? Instance::Find(section) : nullptr;
	auto *drawable = instance ? static_cast<cdc::InstanceDrawable*>(instance->instanceDrawable) : nullptr;
	const cdc::Matrix *bones = instance ? instance->GetTransformComponent().m_matrix : nullptr;
	auto *model = instance ? instance->GetMeshComponent().GetBaseModel() : nullptr;
	if (!drawable || drawable->m_renderModelInstances.empty() || !bones || !model)
		return false;
	const uint32_t numBones = model->GetNumSegments();
	auto *shown = static_cast<cdc::CommonRenderModelInstance*>(drawable->getSelectedRMI());
	auto *mesh = shown ? const_cast<cdc::RenderMesh*>(shown->GetRenderMesh())->getMesh() : nullptr;
	if (!mesh || !prop->cameraBone || prop->cameraBone >= numBones) { // 0 is the object itself, which looks nowhere
		std::fprintf(stderr, "Device screen: %x has no camera, its movie is shown in the window\n", section);
		return false;
	}
	auto *groups = shown->getPersistentPGData();
	triangles = cdc::MeshTriangles(*mesh, [&](uint32_t group) {
		return groups[group].material && groups[group].material->UsesInstanceTexture(1);
	});
	if (triangles.empty()) {
		std::fprintf(stderr, "Device screen: %x has none on its model, its movie is shown in the window\n", section);
		return false;
	}
	cameraBone = prop->cameraBone;
	lookAtMarker = prop->lookAtMarker;
	float fov = ownFov;
	if (prop->fovBone < numBones && prop->fovOriginBone < numBones)
		fov = SCREEN_Fov(bones[prop->fovOriginBone], bones[prop->fovBone], ownFov);
	view = Look(instance, fov);
	texture = std::make_unique<MovieTexture>(device);
	SetTexture(texture.get());
	open = true;
	std::fprintf(stderr, "Device screen: %x shows its movie on %zu triangles, camera at bone %u, field of view %.0f degrees\n",
		section, triangles.size(), cameraBone, fov * 57.29578f);
	return true;
}

void DeviceScreen::SetImage(ID3D11ShaderResourceView *image) {
	if (texture)
		texture->SetImage(image);
}

void DeviceScreen::Close() {
	if (texture)
		SetTexture(nullptr);
	texture.reset();
	triangles.clear();
	open = false;
}

void DeviceScreen::Update(float seconds) {
	Instance *instance = open ? Instance::Find(section) : nullptr;
	if (instance && instance->GetTransformComponent().m_matrix) // it can move, for example in an elevator
		view = Look(instance, view.fov);
	camera.Update(instance ? &view : nullptr, seconds);
}

bool DeviceScreen::Point(float aspect, float x, float y, float uv[2]) const {
	Instance *instance = open ? Instance::Find(section) : nullptr;
	const cdc::Matrix *bones = instance ? instance->GetTransformComponent().m_matrix : nullptr;
	return bones && SCREEN_Hit(triangles, bones[0], view.position, SCREEN_Ray(view, aspect, x, y), uv);
}
