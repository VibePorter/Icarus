#include "Anchor.h"
#include "cdcMath/MatrixInlines.h"
#include "cdcWorld/Instance.h"

using namespace cdc;

Anchor Anchor::Of(Instance *instance, int16_t marker) { // 0x5F0B30
	Anchor anchor {uint32_t(instance->introUniqueID)};
	if (marker > 0)
		anchor.kind = SEGMENT, anchor.number = marker;
	else if (dtp::Model *model = marker && instance->GetNumModels() ? instance->GetMeshComponent().GetBaseModel() : nullptr)
		if (const uint32_t number = InstanceMarkers::Find(model, uint32_t(-marker)); number != InstanceMarkers::none)
			anchor.kind = MARKER, anchor.number = number;
	return anchor;
}

Matrix Anchor::GetRotation() const {
	Matrix result = identity4x4;
	Instance *instance = Instance::Find(introUniqueID);
	if (!instance)
		return result;
	Euler angles = instance->rotation;
	result.Build_XYZOrder(angles.vec128);
	const Matrix *matrices = instance->GetTransformComponent().m_matrix;
	auto& mesh = instance->GetMeshComponent();
	if (kind == ORIGIN || !matrices || !instance->GetNumModels())
		return result;
	Matrix local = identity4x4;
	int32_t segment = int32_t(number);
	if (kind == MARKER) {
		const HMarker *marker = instance->markers.Get(
			instance->GetModels(), instance->GetNumModels(), mesh.m_currentBaseModel, number, segment);
		if (!marker)
			return result;
		float markerAngles[] = {marker->rotation[0], marker->rotation[1], marker->rotation[2]};
		local.Build_XYZOrder(markerAngles);
		if (segment == -1) // not on the instance
			return local;
	}
	dtp::Model *model = mesh.GetBaseModel();
	if (!model || segment < 0 || uint32_t(segment) >= model->GetNumSegments())
		return result;
	result = matrices[segment] * local;
	for (uint32_t i = 0; i < 3; i++)
		result.m[3][i] = 0.0f;
	return result;
}

Vector3 Anchor::GetPosition() const { // 0x602E50, 0x6030D0, 0x612A00
	Instance *instance = Instance::Find(introUniqueID);
	if (!instance)
		return {};
	const Matrix *matrices = instance->GetTransformComponent().m_matrix;
	auto& mesh = instance->GetMeshComponent();
	if (kind == ORIGIN || !matrices || !instance->GetNumModels())
		return instance->position;
	Vector3 local {};
	int32_t segment = int32_t(number);
	if (kind == MARKER) {
		const HMarker *marker = instance->markers.Get(
			instance->GetModels(), instance->GetNumModels(), mesh.m_currentBaseModel, number, segment);
		if (!marker)
			return instance->position;
		local = Vector3 {marker->position[0], marker->position[1], marker->position[2], 0.0f};
		if (segment == -1) // not on the instance
			return local;
	}
	dtp::Model *model = mesh.GetBaseModel();
	if (!model || segment < 0 || uint32_t(segment) >= model->GetNumSegments()) // not checked in retail
		return instance->position;
	Vector3 position = matrices[segment] * local;
	position.w = 0.0f;
	return position;
}
