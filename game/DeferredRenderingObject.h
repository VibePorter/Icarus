#pragma once
#include <cstddef>
#include <cstdint>
#include "cdcMath/Math.h"
#include "cdcWorld/InstanceDrawable.h"
#include "Billboard.h"
#include "DistanceFade.h"
#include "LightAnimation.h"
#include "PackedVector.h"

namespace cdc { class CommonMaterial; class TextureMap; }

struct DeferredRenderingInstanceParam {
	uint8_t mode;
	uint8_t matrixP;
	uint8_t matrixQ;
	uint8_t multiplyMode;
};

struct DeferredRenderingExtraData {
	uint8_t gap0[4];
	PackedBytesAndScale packedVectors[4]; // 4
	cdc::Vector plainVectors[4]; // 24
	cdc::TextureMap *texture[4]; // 64
	uint8_t gap74[4];
	float scale[3]; // 78
	float float84;
	float angle88;
	DistanceFade fade; // 8C
	float floatA8;

	uint8_t gapAC[9];
	uint8_t sourceSpaceB5;
	uint8_t targetSpaceB6;
	uint8_t instanceParamFromMatrixB7;
	DeferredRenderingInstanceParam params[8]; // B8
	uint8_t byteD8;
	cdc::CommonMaterial *material; // DC
	uint8_t lightRatherThanCorona; // E0
	uint8_t scaleModeE1;
	uint8_t byteE2;
	uint8_t byteE3;
	dtp::LightAnimations animations; // E4
	uint32_t numBillboards; // 114
	Billboard *billboards; // 118
};

static_assert(sizeof(void*) != 4 || sizeof(DeferredRenderingExtraData) == 0x11C);

// A light that effects switch on for a moment (.dlfxdata). Begins like one of a level. Read by 0x718570
struct EffectLight : DeferredRenderingExtraData {
	uint16_t shape; // 11C, index in the list of objects
	uint16_t pad11E;
	uint32_t weaponMarker; // 120, instead of the place if a weapon has the effect
	uint32_t placeKind; // 124, 1 for a segment of the object, 0 for a marker
	uint32_t place; // 128

	int16_t Marker() const { return placeKind == 1 ? int16_t(place) : placeKind == 0 ? int16_t(-int32_t(place)) : int16_t(0); } // as Anchor::Of has it
};

static_assert(sizeof(void*) != 4 || (offsetof(EffectLight, shape) == 0x11C && sizeof(EffectLight) == 0x12C));
static_assert(sizeof(void*) != 4 || offsetof(DeferredRenderingExtraData, texture) == 0x64);
static_assert(sizeof(void*) != 4 || offsetof(DeferredRenderingExtraData, material) == 0xDC);
static_assert(sizeof(void*) != 4 || offsetof(DeferredRenderingExtraData, billboards) == 0x118);
static_assert(sizeof(void*) != 4 || offsetof(DeferredRenderingExtraData, animations) == 0xE4);

struct DeferredRenderingObject {
	static cdc::Vector getScale(DeferredRenderingExtraData const&); // of the model that is drawn
	class Drawable : public cdc::InstanceDrawable {
	public:
		Drawable(Instance*);
		void GetBoundingVolume(cdc::BasicCullingVolume*) override;
		void draw(cdc::Matrix *, float) override;
		const LightState& GetState() const { return state; }
		void SetState(const LightState&);

		static cdc::Vector calcInstanceParamRow(
			DeferredRenderingInstanceParam param,
			cdc::Vector *vec0,
			cdc::Vector *vec1,
			cdc::Vector *vec2,
			cdc::Vector *vec3,
			cdc::Vector *vec4,
			cdc::Vector *vec5,
			cdc::Vector *vec6,
			cdc::Vector *vec7,
			cdc::Vector *vec8,
			float value9
		);
	private:
		LightState state;
		const dtp::LightColors *GetColors(const DeferredRenderingExtraData&) const;
	};
};

// The matrix gets the rotation and size of the light. `animated` is what its animation gives now
void hackCalcInstanceParams(DeferredRenderingExtraData *extra, cdc::Matrix *matrix, cdc::Vector4 *instanceParams, const LightColor *animated = nullptr);
