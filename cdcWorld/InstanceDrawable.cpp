#include "InstanceDrawable.h"
#include "cdcWorld/cdcWorldTypes.h" // for dtp::Model
#include "cdcWorld/CalcSkeleton.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Object.h"
#include "cdcRender/CommonRenderDevice.h"
#include "cdcRender/DrawGroups.h"
#include "cdcRender/Culling/BasicPrimitives.h"
#include "cdcRender/Culling/BasicPrimitives_inlines.h" // for SetFromMinMax
#include "cdcRender/PCDX11Material.h"
#include "cdcRender/PCDX11MatrixState.h"
#include "cdcRender/RenderMesh.h"

#include "cdcRender/PCDX11RenderDevice.h" // HACK
#include "cdcRender/PCDX11RenderModelInstance.h" // HACK
#include "game/DeferredRenderingObject.h" // HACK

namespace cdc {

InstanceDrawable *InstanceDrawable::s_pFirstDirty = nullptr;
InstanceDrawable *InstanceDrawable::s_pLastDirty = nullptr;

dtp::Model *MeshComponent::GetModel() {
	dtp::Model **models = m_instance->GetModels();
	return models[m_currentRenderModel];
}

dtp::Model *MeshComponent::GetBaseModel() {
	dtp::Model **models = m_instance->GetModels();
	return models[m_currentBaseModel];
}

bool MeshComponent::SetRenderModel(uint32_t index) {
	dtp::Model **models = m_instance->GetModels();
	if (index >= m_instance->GetNumModels() || !models[index])
		return false;
	// TODO: SetModel does not reallocate the matrices either
	if (models[index]->GetNumSegments() > models[m_currentBaseModel]->GetNumSegments())
		return false;
	m_currentRenderModel = index;
	if (m_instance->instanceDrawable)
		static_cast<InstanceDrawable*>(m_instance->instanceDrawable)->AddToDirtyList();
	return true;
}

void MeshComponent::SetModel(uint32_t index) {
	dtp::Model **models = m_instance->GetModels();
	dtp::Model *baseModel = models[m_currentBaseModel];
	SetModel(index, baseModel);
}

void MeshComponent::SetModel(uint32_t index, dtp::Model *baseModel) {
	dtp::Model **models = m_instance->GetModels();
	dtp::Model *model = models[index];
	auto& transform = m_instance->GetTransformComponent();

	// how many matrices are needed
	uint32_t numMatrices = model->GetNumSegments();
	if (transform.GetNotAnimated() == false)
		numMatrices += 1 + model->numVirtSegments;

	// allocate / reallocate as necessary
	if (transform.m_matrix) {
		if (model == baseModel) {
			m_currentRenderModel = index;

		} else {
			uint32_t numBaseMatrices = baseModel->GetNumSegments();
			if (transform.GetNotAnimated() == false)
				numBaseMatrices += 1 + baseModel->numVirtSegments;

			m_currentRenderModel = index;
			m_currentBaseModel = index;
			
			if (numMatrices != numBaseMatrices) {
				// TODO
			}
		}
	} else {
		transform.matrixBuffer = new cdc::Matrix[numMatrices];
		transform.m_matrix = transform.matrixBuffer;
		if (transform.GetNotAnimated() == false)
			transform.m_matrix++; // m_matrix[-1] is now a valid location

		// TODO

		m_currentRenderModel = index;
		m_currentBaseModel = index;
	}

	if (numMatrices <= 1 || (m_instance->object->dtpData->dword0 & 0x20000000))
		transform.m_rootMatrix = 0;
	else
		transform.m_rootMatrix = 1;

	// HACK
	m_instance->InitEditorPose(model);
}


InstanceDrawable::InstanceDrawable(Instance *instance) :
	m_instance(instance)
{
	uint32_t numModels = instance->GetNumModels();
	dtp::Model **models = instance->GetModels();

	m_renderModelInstances.resize(numModels);
	for (uint32_t i=0; i<numModels; i++)
		m_renderModelInstances[i] = g_renderDevice->createRenderModelInstance(models[i]->renderMesh);

	m_pMatrixState = g_renderDevice->createMatrixState();

	// this ensures that SceneLayer::Update/UpdateInstances creates a SceneEntity for this Instance
	AddToDirtyList();
}

void InstanceDrawable::EnableNoDraw() {
	bool before = QueryNoDraw();
	flags |= 4;
	bool after = QueryNoDraw();
	if (before != after)
		AddToDirtyList();
}

void InstanceDrawable::DisableNoDraw() {
	bool before = QueryNoDraw();
	flags &= ~4;
	bool after = QueryNoDraw();
	if (before != after)
		AddToDirtyList();
}

void InstanceDrawable::SetCinematicNoDraw(bool noDraw) {
	const bool before = QueryNoDraw();
	flags = noDraw ? flags | 0x10 : flags & ~0x10;
	if (before != QueryNoDraw())
		AddToDirtyList();
}

bool InstanceDrawable::QueryNoDraw() const {
	return (flags & 0xF4) != 0;
}

RenderModelInstance *InstanceDrawable::getSelectedRMI() {
	MeshComponent& meshComponent = m_instance->GetMeshComponent();
	return m_renderModelInstances[meshComponent.GetCurrentRenderModelIndex()];
}

void InstanceDrawable::GetBoundingVolume(BasicCullingVolume *volume) {

	// HACK
	bool skydome = (m_instance->object->dtpData->dword4 & 0x100) != 0;
	if (skydome) {
		volume->m_type = kVolumeEverything;
		return;
	}

	Vector center, min, max;
	float radius;

	if (GetBoundingSphere(&center, &radius)) {
		CullingSphere sphere {center};
		const float minimumRadius = 1.0f / 0x4000;
		if (radius < minimumRadius)
			radius = minimumRadius;
		sphere.m_sphereEq.w = radius;
		volume->m_data.sphere = sphere;
		volume->m_type = kVolumeSphere;

	} else if (GetBoundingBox(&min, &max)) {
		CullingBox box;
		box.SetFromMinMax({min}, {max});
		volume->m_data.box = box;
		volume->m_type = kVolumeBox;

	} else {
		volume->m_type = kVolumeEverything;
	}
}

// called from cdc::Scene::RenderWithoutCellTracing for example
void InstanceDrawable::draw(Matrix *matrix, float) { // line 1243

	// When the render model uses bones, the matrices will be taken from
	// the transform component, else the matrix argument will be used.
	// It's provided from SceneEntity::m_matrix, which in turn is populated
	// from the first matrix of the transform component via UpdateInstances.

	if (m_renderModelInstances.empty())
		return; // HACK

	// Effects, volumes and markers have a box as their model, for the editor. Retail gives them no
	// scene flags (0x60BCBB), and the scene skips what has none (0x5C46B5).
	if (m_instance->object->dtpData->dword0 & 0x80000)
		return;

	// TODO
	MeshComponent& meshComponent = m_instance->GetMeshComponent();
	dtp::Model *model = meshComponent.GetModel();
	cdc::RenderModelInstance *rmi = m_renderModelInstances[meshComponent.GetCurrentRenderModelIndex()];

	if (model && rmi) {
		if (dynamic_cast<DeferredRenderingObject::Drawable*>(this)) { // HACK
			auto *scene = static_cast<PCDX11RenderModelInstance*>(rmi)->renderDevice->getScene();
			Matrix project = scene->projectMatrix;
			project.m[0][2] *= 0.00001;
			project.m[1][2] *= 0.00001;
			project.m[2][2] *= 0.00001;
			project.m[3][2] *= 0.00001;
			rmi->SetProjectionOverride(&project);
		}

		bool skydome = (m_instance->object->dtpData->dword4 & 0x100) != 0;
		if (skydome) {
			float observer[4] = {0.f, 0.f, 0.f, 0.f};
			g_renderDevice->getScene()->getCameraPosition(observer);
			Matrix skyMatrix = identity4x4;
			skyMatrix.m[3][0] = observer[0];
			skyMatrix.m[3][1] = observer[1];
			skyMatrix.m[3][2] = observer[2];
			rmi->SetDrawBehindAll(true);
			PrepareMatrixState(&skyMatrix, model, rmi, true);

		} else {
			PrepareMatrixState(matrix, model, rmi, false); // matrix is only used for 0 bones case
		}
		const auto record = [&](RenderModelInstance *instance) {
			instance->recordDrawables(m_pMatrixState);
			if (highlight > 0.f)
				static_cast<PCDX11RenderModelInstance*>(instance)->recordHighlight(m_pMatrixState, highlight);
		};
		if (const uint32_t hidden = meshComponent.hiddenGroups) { // the render instance can be shared, so only for this
			ModelData *mesh = model->renderMesh->getMesh();
			PersistentPGData *parts = rmi->getPersistentPGData();
			const uint32_t count = mesh && parts ? mesh->primGroupCount : 0;
			std::vector<bool> before(count);
			for (uint32_t i = 0; i < count; i++) {
				before[i] = parts[i].hide;
				auto *material = parts[i].material;
				parts[i].hide = before[i] || IsGroupHidden(hidden, mesh->primGroups[i].dword20, material ? material->GetId() : 0);
			}
			record(rmi);
			for (uint32_t i = 0; i < count; i++)
				parts[i].hide = before[i];
		} else
			record(rmi);

		for (auto& addRMI : m_additionalModelInstances) {
			record(addRMI.m_pRMI);
		}
	}
}

bool InstanceDrawable::GetBoundingSphere(Vector *pCenter, float *pRadius) {
	// TODO
	return false;
}

bool InstanceDrawable::GetBoundingBox(Vector *pMin, Vector *pMax) {
	// HACK
	MeshComponent& meshComponent = m_instance->GetMeshComponent();
	const uint32_t index = meshComponent.GetCurrentRenderModelIndex();
	if (index >= m_renderModelInstances.size() || !m_renderModelInstances[index])
		return false;
	cdc::RenderModelInstance *rmi = m_renderModelInstances[index];
	cdc::RenderMesh const *rm = rmi->GetRenderMesh();
	return rm->getBoundingBox(*(Vector3*)pMin, *(Vector3*)pMax);
}

InstanceDrawable::~InstanceDrawable() {
	for (auto *rmi : m_renderModelInstances)
		delete rmi;
	for (auto& addRMI : m_additionalModelInstances)
		if (addRMI.m_hasOwnership)
			delete addRMI.m_pRMI;
	delete m_pMatrixState;
	RemoveFromDirtyList();
}

void InstanceDrawable::PrepareMatrixState(Matrix *matrix, dtp::Model *model, RenderModelInstance *rmi, bool force) { // line 1880
	if (true || force) {
		auto boneCount = rmi->GetRenderMesh()->getBoneCount();
		m_pMatrixState->resize(boneCount);
		if (boneCount) {
			auto *inMatrices = m_instance->GetTransformComponent().m_matrix;
			auto *poseData = static_cast<cdc::PCDX11MatrixState*>(m_pMatrixState)->poseData;
			auto *outMatrices = reinterpret_cast<cdc::Matrix*>(poseData->getMatrix(0));
			outMatrices[0] = inMatrices[0];
			CalcSkeletonMatrices(model, inMatrices, boneCount, m_pMatrixState);
		} else {
			auto *poseData = static_cast<cdc::PCDX11MatrixState*>(m_pMatrixState)->poseData;
			auto *pMatrix = reinterpret_cast<cdc::Matrix*>(poseData->getMatrix(0));
			*pMatrix = *matrix;
		}
	}
}

void InstanceDrawable::AddToDirtyList() { // 2038
	// dirty list is processed by SceneLayer::Update/UpdateInstances
	if (flags & 8)
		return;
	flags |= 8;

	m_pPrevDirty = s_pLastDirty;
	m_pNextDirty = nullptr;
	if (s_pLastDirty) {
		s_pLastDirty->m_pNextDirty = this;
		s_pLastDirty = this;
		// TODO
	} else {
		s_pFirstDirty = this;
		s_pLastDirty = this;
	}
}

void InstanceDrawable::RemoveFromDirtyList() { // 2052
	if (!(flags & 8))
		return;
	flags &= ~8;

	if (m_pPrevDirty)
		m_pPrevDirty->m_pNextDirty = m_pNextDirty;
	else
		s_pFirstDirty = m_pNextDirty;

	if (m_pNextDirty)
		m_pNextDirty->m_pPrevDirty = m_pPrevDirty;
	else
		s_pLastDirty = m_pPrevDirty;

	// HACK
	m_pNextDirty = nullptr;
	m_pPrevDirty = nullptr;
}

}
