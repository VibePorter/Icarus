#include <algorithm>
#include <cmath>
#include "CoronasManager.h"
#include "DeferredRenderingObject.h"
#include "cdcRender/CommonMaterial.h"
#include "cdcRender/CommonScene.h"
#include "cdcRender/CommonRenderDevice.h"
#include "cdcRender/Culling/BasicPrimitives_inlines.h"
#include "cdcRender/CommonRenderModelInstance.h"
#include "cdcSys/Assert.h"
#include "cdcMath/MatrixInlines.h"
#include "cdcWorld/GameTracker.h"
#include "cdcWorld/Instance.h"
#include "cdcResource/DTPTypes.h"

using namespace cdc;

static bool cachedMatrixValid[16];
static Matrix cachedMatrix[16];
static uint32_t lastFrame = 0xffffffff;

// probably like this:
// 0 object space
// 1 world space
// 2 camera space
// 3 view space

static void cachedMatrixMulChain_setup(Matrix *objToWorld, Matrix *worldToObj) {

	cachedMatrixValid[2] = false;  // 0 2
	cachedMatrixValid[3] = false;  // 0 3
	cachedMatrixValid[8] = false;  // 2 0
	cachedMatrixValid[12] = false; // 3 0

	cachedMatrix[1] = *objToWorld;
	cachedMatrix[4] = *worldToObj;
	cachedMatrixValid[1] = true;  // 0 1
	cachedMatrixValid[4] = true;  // 1 0

	uint32_t thisFrame = g_renderDevice->getSceneCreationCount();
	if (lastFrame != thisFrame) {
		lastFrame = thisFrame;

		// fill in the identity matrices
		for (uint32_t i=0; i<4; i++) {
			cachedMatrix[5 * i] = identity4x4;
			cachedMatrixValid[5 * i] = true;
		}

		RenderViewport *viewport = g_renderDevice->getCurViewport();
		cachedMatrix[9] = viewport->viewMatrix; // 2 1
		cdc::OrthonormalInverse3x4(&cachedMatrix[6], cachedMatrix[9]); // 1 2

		CommonScene *scene = g_renderDevice->getScene();
		cachedMatrix[11] = scene->getProjectMatrix(); // 2 3
		// TODO invert [11] into [14] // 3 2

		cachedMatrix[7] = cachedMatrix[11] * cachedMatrix[6]; // 1 3
		// TODO cachedMatrix[13] = cachedMatrix[9] * cachedMatrix[14]; // 3 1


		cachedMatrixValid[6] = true;
		cachedMatrixValid[7] = true;
		cachedMatrixValid[9] = true;
		cachedMatrixValid[11] = true;
		// cachedMatrixValid[13] = true;
		// cachedMatrixValid[14] = true;
	}
}

static Matrix *cachedMatrixMulChain_eval(int p, int q) {
	uint32_t index = 4*p + q;
	if (cachedMatrixValid[index] == false) {
		Matrix *lhs, *rhs;
		if (p < q) {
			if (p+1 == q) { FatalError("infinite loop"); return nullptr; }
			lhs = cachedMatrixMulChain_eval(p+1, q);
			rhs = cachedMatrixMulChain_eval(p, p+1);
		} else {
			if (p == q+1) { FatalError("infinite loop"); return nullptr; }
			lhs = cachedMatrixMulChain_eval(q+1, q);
			rhs = cachedMatrixMulChain_eval(p, q+1);
		}

		cachedMatrix[index] = *lhs * *rhs; // matrix multiply
		cachedMatrixValid[index] = true;
	}

	return &cachedMatrix[index];
}

Vector DeferredRenderingObject::Drawable::calcInstanceParamRow(
	DeferredRenderingInstanceParam param,
	Vector *vec0,
	Vector *vec1,
	Vector *vec2,
	Vector *vec3,
	Vector *vec4,
	Vector *vec5,
	Vector *vec6,
	Vector *vec7,
	Vector *scale,
	float angle
) {
	// for deferred_fast_omni_diffuse it's like this
	// (taken from det_city_limb_clinic.drm section 0)
	// 3f250: 00000408
	// 3f254: 00ceecd8 packedVectors[0].packed
	// 3f258: 3f19999a packedVectors[0].scale
	// 3f25c: ff000000 packedVectors[1].packed
	// 3f260: 3f800000 packedVectors[1].scale
	// 3f264: ff000000 packedVectors[2].packed
	// 3f268: 3f800000 packedVectors[2].scale
	// 3f26c: ffffffff packedVectors[3].packed
	// 3f270: 3f800000 packedVectors[3].scale
	// 3f274: 3f800000 00000000 00000000 00000000 plainVectors[0]
	// 3f284: 00000000 3f800000 00000000 00000000 plainVectors[1]
	// 3f294: 00000000 00000000 3f800000 00000000 plainVectors[2]
	// 3f2a4: 00000000 00000000 00000000 3f800000 plainVectors[3]
	// 3f2b4: 00000000
	// 3f2b8: 00000000
	// 3f2bc: 00000000
	// 3f2c0: 00000000
	// 3f2c4: 00000000
	// 3f2c8: 43610000
	// 3f2cc: 00000000
	// 3f2d0: 00000000
	// 3f2d4: 3f800000
	// 3f2d8: 42b40000
	// 3f2dc: 00000000
	// 3f2e0: 459426ad
	// 3f2e4: 44c588e7
	// 3f2e8: 00000000
	// 3f2ec: 454588e7
	// 3f2f0: 44c588e7
	// 3f2f4: 3f000000
	// 3f2f8: c6200000
	// 3f2fc: 00000000
	// 3f300: pointer ->
	// 3f304: 00000000
	// 3f308: 0002010d instanceParamRow[0] mode = 13  P=1 Q=2   viewspace position
	// 3f30c: 00040400 instanceParamRow[1] mode =  0  no xform  color
	// 3f310: 00040409 instanceParamRow[2] mode =  9  no xform  inverse radius
	// 3f314: 00040404 instanceParamRow[3] mode =  4  no xform  light scale
	// 3f318: 00040408 instanceParamRow[4] mode =  8  no xform  unknown
	// 3f31c: 00040424 $... instanceParamRow[5] skipped
	// 3f320: 00040424 $... instanceParamRow[6] skipped
	// 3f324: 00040424 $... instanceParamRow[7] skipped

	Vector v;
	int p, q, row;

	switch (param.mode) {

	case 0: v = *vec0; break;
	case 1: v = *vec1; break;
	case 2: v = *vec2; break;
	case 3: v = *vec3; break;
	case 4: v = *vec4; break;
	case 5: v = *vec5; break;
	case 6: v = *vec6; break;
	case 7: v = *vec7; break;

	case 8: v = {scale->x, scale->y, scale->z, 1.0f}; break;
	case 9: v = {1.0f/scale->x, 1.0f/scale->y, 1.0f/scale->z, 1.0f}; break;

	case 10: p=0; q=1; row=0; goto matrix_row;
	case 11: p=0; q=1; row=1; goto matrix_row;
	case 12: p=0; q=1; row=2; goto matrix_row;
	case 13: p=0; q=1; row=3; goto matrix_row;

	case 14: p=1; q=2; row=0; goto matrix_row;
	case 15: p=1; q=2; row=1; goto matrix_row;
	case 16: p=1; q=2; row=2; goto matrix_row;
	case 17: p=1; q=2; row=3; goto matrix_row;

	case 18: p=2; q=3; row=0; goto matrix_row;
	case 19: p=2; q=3; row=1; goto matrix_row;
	case 20: p=2; q=3; row=2; goto matrix_row;
	case 21: p=2; q=3; row=3; goto matrix_row;

	case 22: p=1; q=0; row=0; goto matrix_row;
	case 23: p=1; q=0; row=1; goto matrix_row;
	case 24: p=1; q=0; row=2; goto matrix_row;
	case 25: p=1; q=0; row=3; goto matrix_row;

	case 26: p=2; q=1; row=0; goto matrix_row;
	case 27: p=2; q=1; row=1; goto matrix_row;
	case 28: p=2; q=1; row=2; goto matrix_row;
	case 29: p=2; q=1; row=3; goto matrix_row;

	case 30: p=3; q=2; row=0; goto matrix_row;
	case 31: p=3; q=2; row=1; goto matrix_row;
	case 32: p=3; q=2; row=2; goto matrix_row;
	case 33: p=3; q=2; row=3; goto matrix_row;

	matrix_row: {
		Matrix *m = cachedMatrixMulChain_eval(p, q);
		if (!m)
			FatalError("infinite loop requesting %d %d", p, q);
		v = {m->m[row][0], m->m[row][1], m->m[row][2], m->m[row][3]};
		break;
	}

	case 35: v = {1.0f/scale->x, 1.0f/scale->y, 1.0f/scale->z, cosf(angle*3.141592741012573f/360.f)}; break;

	case 34:
	default:
		// FatalError("not implemented mode=%d", param.mode);
		return {};
	}

	if (param.matrixP != 4 && param.matrixQ != 4) {
		Matrix *m = cachedMatrixMulChain_eval(param.matrixP, param.matrixQ);
		if (param.multiplyMode == 0) {
			v = (*m) * Vector4{v};

		} else {
			// Matrix3x3 multiplication
			v = {
				m->m[0][0] * v.x + m->m[1][0] * v.y + m->m[2][0] * v.z,
				m->m[0][1] * v.x + m->m[1][1] * v.y + m->m[2][1] * v.z,
				m->m[0][2] * v.x + m->m[1][2] * v.y + m->m[2][2] * v.z,
				m->m[0][3] * v.x + m->m[1][3] * v.y + m->m[2][3] * v.z,
			};

			if (param.multiplyMode == 2)
				v = v.Normalize3();
		}
	}

	return v;
}

Vector DeferredRenderingObject::getScale(DeferredRenderingExtraData const& extra) {
	Vector scale {extra.scale[0], extra.scale[1], extra.scale[2], 0.0f};

	if (extra.scaleModeE1 == 1) {
		scale.y = scale.x;
		scale.z = scale.x;
	} else if (extra.scaleModeE1 == 2) { // a cone, with its length and opening angle
		float s = sin(extra.angle88 * 3.141592741012573f / 356.f);
		float x = scale.x;
		scale.x = scale.y = sqrt( x*x*s*s / (1-s*s) );
		scale.z = x;
	}
	return scale;
}

void hackCalcInstanceParams(DeferredRenderingExtraData *extra, Matrix *m, Vector4 *instanceParams, const LightColor *animated) {
	Vector unpacked0 = extra->packedVectors[0].unpack();
	Vector unpacked1 = extra->packedVectors[1].unpack();
	Vector unpacked2 = extra->packedVectors[2].unpack();
	Vector unpacked3 = extra->packedVectors[3].unpack();
	Vector scale = DeferredRenderingObject::getScale(*extra);
	if (animated) { // 0x6EE170, 0x6EDC30
		const Vector color {animated->color[0], animated->color[1], animated->color[2], animated->color[3]};
		for (Vector *v : {&unpacked0, &unpacked1, &unpacked2, &unpacked3})
			*v = {v->x * color.x, v->y * color.y, v->z * color.z, v->w * color.w};
		scale = {scale.x * animated->scale, scale.y * animated->scale, scale.z * animated->scale, 0.f};
	}

	Matrix objToWorld = *m;
	Matrix worldToObj;
	cdc::OrthonormalInverse3x4(&worldToObj, objToWorld);

	objToWorld.m[0][0] *= scale.x;
	objToWorld.m[0][1] *= scale.x;
	objToWorld.m[0][2] *= scale.x;
	objToWorld.m[0][3] *= scale.x;
	objToWorld.m[1][0] *= scale.y;
	objToWorld.m[1][1] *= scale.y;
	objToWorld.m[1][2] *= scale.y;
	objToWorld.m[1][3] *= scale.y;
	objToWorld.m[2][0] *= scale.z;
	objToWorld.m[2][1] *= scale.z;
	objToWorld.m[2][2] *= scale.z;
	objToWorld.m[2][3] *= scale.z;

	// write the modified matrix back out
	*m = objToWorld;

	if (!instanceParams)
		return;

	Vector invScale {1.0f/scale.x, 1.0f/scale.y, 1.0f/scale.z, 0.0f};
	worldToObj.m[0][0] *= invScale.x;
	worldToObj.m[0][1] *= invScale.y;
	worldToObj.m[0][2] *= invScale.z;
	worldToObj.m[1][0] *= invScale.x;
	worldToObj.m[1][1] *= invScale.y;
	worldToObj.m[1][2] *= invScale.z;
	worldToObj.m[2][0] *= invScale.x;
	worldToObj.m[2][1] *= invScale.y;
	worldToObj.m[2][2] *= invScale.z;
	worldToObj.m[3][0] *= invScale.x;
	worldToObj.m[3][1] *= invScale.y;
	worldToObj.m[3][2] *= invScale.z;

	cachedMatrixMulChain_setup(&objToWorld, &worldToObj);

	// distance fading
	Matrix *cameraToWorld = cachedMatrixMulChain_eval(2, 1);
	Matrix *objectToWorld = cachedMatrixMulChain_eval(0, 1);
	Vector3 distVec = Vector3{
		cameraToWorld->m[3][0] - objectToWorld->m[3][0],
		cameraToWorld->m[3][1] - objectToWorld->m[3][1],
		cameraToWorld->m[3][2] - objectToWorld->m[3][2],
	};
	float dist = sqrtf(Dot3(distVec, distVec));
	float fade = extra->fade.eval(dist);
	if (fade == 0.f)
		return;
	if (fade < 1.f) {
		unpacked0 = unpacked0 * fade;
		unpacked1 = unpacked1 * fade;
		unpacked2 = unpacked2 * fade;
		unpacked3 = unpacked3 * fade;
	}

	//
	uint32_t i = 0;

	if (extra->instanceParamFromMatrixB7) {
		if (extra->sourceSpaceB5 != 4 && extra->targetSpaceB6 != 4) {
			Matrix *m = cachedMatrixMulChain_eval(extra->sourceSpaceB5, extra->targetSpaceB6);
			instanceParams[0] = {m->m[0][0], m->m[0][1], m->m[0][2], m->m[0][3]};
			instanceParams[1] = {m->m[1][0], m->m[1][1], m->m[1][2], m->m[1][3]};
			instanceParams[2] = {m->m[2][0], m->m[2][1], m->m[2][2], m->m[2][3]};
			instanceParams[3] = {m->m[3][0], m->m[3][1], m->m[3][2], m->m[3][3]};
		}
		i = 4; // skip these four in the next loop
	}

	for (; i<8; i++) {
		auto& param = extra->params[i];
		if (param.mode != 36) {
			instanceParams[i] = Vector4{DeferredRenderingObject::Drawable::calcInstanceParamRow(
				param,
				&unpacked0,
				&unpacked1,
				&unpacked2,
				&unpacked3,
				&extra->plainVectors[0],
				&extra->plainVectors[1],
				&extra->plainVectors[2],
				&extra->plainVectors[3],
				&scale,
				extra->angle88
			)};
		}
	}
}

DeferredRenderingObject::Drawable::Drawable(Instance *instance) :
	cdc::InstanceDrawable(instance)
{
}

void DeferredRenderingObject::Drawable::SetState(const LightState& to) {
	state = to;
	AddToDirtyList(); // the volume below can be another one
}

void LIGHT_Do(uint32_t id, LightCommand command, const dtp::LightAnimations *animations) {
	Instance *instance = Instance::Find(id);
	auto *light = instance ? dynamic_cast<DeferredRenderingObject::Drawable*>(instance->instanceDrawable) : nullptr;
	if (!light)
		return;
	LightState state = light->GetState();
	state.Do(command, animations, gameTrackerX.Milliseconds());
	light->SetState(state);
}

// What a script gave it, or its own. Null if it has none or if it is not loaded
template<class T> static const T *findAnimation(const LightState::Part& part, uint32_t own) {
	const T *animation = part.animation ? getDtp<T>(part.animation) : nullptr;
	return animation || !own ? animation : getDtp<T>(own);
}

const dtp::LightColors *DeferredRenderingObject::Drawable::GetColors(const DeferredRenderingExtraData& extra) const {
	return findAnimation<dtp::LightColors>(state.color, extra.animations.colors);
}

void DeferredRenderingObject::Drawable::GetBoundingVolume(cdc::BasicCullingVolume *volume) {

	auto *extra = (DeferredRenderingExtraData*)m_instance->introData;
	if (!extra) {
		InstanceDrawable::GetBoundingVolume(volume);
		return;
	}
	Vector scale = getScale(*extra); // as it is drawn, or lights disappear while they are in view
	float largest = 1.f;
	if (const auto *colors = GetColors(*extra))
		for (uint32_t i = 0; i < colors->numKeys; i++)
			largest = std::max(largest, colors->keys[i].scale);
	scale = {scale.x * largest, scale.y * largest, scale.z * largest, 0.f};
	Matrix scaleMatrix {
		scale.x, 0, 0, 0,
		0, scale.y, 0, 0,
		0, 0, scale.z, 0,
		0, 0, 0, 1
	};

	InstanceDrawable::GetBoundingVolume(volume);
	CullingBox& box = volume->m_data.box;
	box.Transform(scaleMatrix); // assume it's a box

	// Retail turns the box with the light in every frame (0x6EDE30). This one holds it in every position
	if (extra->animations.rotations || state.rotation.animation) {
		float radius = 0.f;
		for (const Vector4 *v : {&box.m_exX, &box.m_exY, &box.m_exZ, &box.m_center})
			radius += std::sqrt(v->x * v->x + v->y * v->y + v->z * v->z);
		box.SetFromCenterAndExtents({Vector{0.f, 0.f, 0.f}}, {Vector{radius, radius, radius}});
	}
}

void DeferredRenderingObject::Drawable::draw(cdc::Matrix *matrix, float arg) {
	// HACK
	auto matrixCopy = *matrix;
	auto *deferredExtraData = (DeferredRenderingExtraData*)m_instance->introData;
	if (!deferredExtraData)
		return;
	// 0x6ED9E0, 0x6EE170
	const auto& own = deferredExtraData->animations;
	const float now = gameTrackerX.Milliseconds();
	LightColor animated;
	if (state.color.enabled)
		if (const auto *colors = GetColors(*deferredExtraData))
			animated = LIGHT_Color(*colors, state.color.playback.value_or(own.color), now - state.color.start);
	if (animated.IsDark())
		return;
	if (state.rotation.enabled)
		if (const auto *rotations = findAnimation<dtp::LightRotations>(state.rotation, own.rotations))
			matrixCopy = matrixCopy * LIGHT_Matrix(LIGHT_Rotation(*rotations, state.rotation.playback.value_or(own.rotation), now - state.rotation.start));

	auto modelIndex = m_instance->GetMeshComponent().GetCurrentRenderModelIndex();
	auto *rmi = static_cast<cdc::CommonRenderModelInstance*>(m_renderModelInstances[modelIndex]);

	if (deferredExtraData->lightRatherThanCorona)
		rmi->baseMask = 0x2000; // deferred lighting
	else
		rmi->baseMask = coronasPass;
	rmi->SetMaterial(~0u, static_cast<cdc::CommonMaterial*>(deferredExtraData->material));
	hackCalcInstanceParams(deferredExtraData, &matrixCopy, rmi->accessInstanceData()->instanceParams, &animated);

	// patch textures
	if (deferredExtraData->texture[0]) rmi->SetInstanceTexture(0, 0, deferredExtraData->texture[0]);
	if (deferredExtraData->texture[1]) rmi->SetInstanceTexture(0, 1, deferredExtraData->texture[1]);
	if (deferredExtraData->texture[2]) rmi->SetInstanceTexture(0, 2, deferredExtraData->texture[2]);
	if (deferredExtraData->texture[3]) rmi->SetInstanceTexture(0, 3, deferredExtraData->texture[3]);

	InstanceDrawable::draw(&matrixCopy, arg);
}
